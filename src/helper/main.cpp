// SPDX-License-Identifier: GPL-3.0-or-later
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <linux/nl80211.h>
#include <memory>
#include <netlink/attr.h>
#include <netlink/errno.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>
#include <netlink/msg.h>
#include <netlink/netlink.h>
#include <netlink/socket.h>
#include <string>
#include <string_view>
#include <unordered_map>

namespace {

struct NlSockDeleter {
    void operator()(nl_sock* sock) const noexcept {
        if (sock != nullptr) {
            nl_socket_free(sock);
        }
    }
};

struct NlMsgDeleter {
    void operator()(nl_msg* msg) const noexcept {
        if (msg != nullptr) {
            nlmsg_free(msg);
        }
    }
};

struct NlCbDeleter {
    void operator()(nl_cb* cb) const noexcept {
        if (cb != nullptr) {
            nl_cb_put(cb);
        }
    }
};

using NlSockPtr = std::unique_ptr<nl_sock, NlSockDeleter>;
using NlMsgPtr = std::unique_ptr<nl_msg, NlMsgDeleter>;
using NlCbPtr = std::unique_ptr<nl_cb, NlCbDeleter>;

int nlErrorCallback(struct sockaddr_nl* /*nla*/, struct nlmsgerr* err, void* arg) {
    *static_cast<int*>(arg) = err->error;
    return NL_STOP;
}

int nlFinishCallback(struct nl_msg* /*msg*/, void* arg) {
    *static_cast<int*>(arg) = 0;
    return NL_SKIP;
}

int nlAckCallback(struct nl_msg* /*msg*/, void* arg) {
    *static_cast<int*>(arg) = 0;
    return NL_STOP;
}

int nlValidNoopCallback(struct nl_msg* /*msg*/, void* /*arg*/) {
    return NL_OK;
}

class Nl80211Scanner {
  public:
    bool ensureInitialized() {
        if (m_sock != nullptr && m_familyId >= 0) {
            return true;
        }
        NlSockPtr sock(nl_socket_alloc());
        if (!sock) {
            return false;
        }
        if (genl_connect(sock.get()) < 0) {
            return false;
        }
        const int familyId = genl_ctrl_resolve(sock.get(), "nl80211");
        if (familyId < 0) {
            return false;
        }
        m_sock = std::move(sock);
        m_familyId = familyId;
        return true;
    }

    int sendCommand(std::uint8_t cmd, std::uint32_t ifIndex, bool includeBroadcastSsid) {
        NlMsgPtr msg(nlmsg_alloc());
        if (!msg) {
            return -NLE_NOMEM;
        }
        if (genlmsg_put(msg.get(), NL_AUTO_PORT, NL_AUTO_SEQ, m_familyId, 0, 0, cmd, 0) ==
            nullptr) {
            return -NLE_NOMEM;
        }
        if (nla_put_u32(msg.get(), NL80211_ATTR_IFINDEX, ifIndex) < 0) {
            return -NLE_MSGSIZE;
        }
        if (includeBroadcastSsid) {
            struct nlattr* ssids = nla_nest_start(msg.get(), NL80211_ATTR_SCAN_SSIDS);
            if (ssids == nullptr) {
                return -NLE_MSGSIZE;
            }
            if (nla_put(msg.get(), 1, 0, "") < 0) {
                return -NLE_MSGSIZE;
            }
            nla_nest_end(msg.get(), ssids);
        }

        NlCbPtr cb(nl_cb_alloc(NL_CB_DEFAULT));
        if (!cb) {
            return -NLE_NOMEM;
        }
        int err = 1;
        nl_cb_set(cb.get(), NL_CB_VALID, NL_CB_CUSTOM, nlValidNoopCallback, nullptr);
        nl_cb_err(cb.get(), NL_CB_CUSTOM, nlErrorCallback, &err);
        nl_cb_set(cb.get(), NL_CB_FINISH, NL_CB_CUSTOM, nlFinishCallback, &err);
        nl_cb_set(cb.get(), NL_CB_ACK, NL_CB_CUSTOM, nlAckCallback, &err);

        const int sent = nl_send_auto(m_sock.get(), msg.get());
        if (sent < 0) {
            return sent;
        }
        while (err > 0) {
            const int rc = nl_recvmsgs(m_sock.get(), cb.get());
            if (rc < 0) {
                if (rc == -NLE_INTR) {
                    continue;
                }
                return rc;
            }
        }
        return err;
    }

  private:
    NlSockPtr m_sock;
    int m_familyId = -1;
};

bool parseStrictIfIndex(std::string_view text, std::uint32_t& outIfIndex) noexcept {
    if (text.empty()) {
        return false;
    }
    std::uint32_t value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint32_t>(ch - '0');
        if (value > 65535U) {
            return false;
        }
    }
    if (value < 1U) {
        return false;
    }
    outIfIndex = value;
    return true;
}

void reply(std::string_view line) {
    std::cout << line << '\n' << std::flush;
}

} // namespace

int main() {
    Nl80211Scanner scanner;
    std::unordered_map<std::uint32_t, std::chrono::steady_clock::time_point> lastScanTime;
    constexpr auto kMinInterval = std::chrono::milliseconds(1000);

    reply("READY");

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (line == "PING") {
            reply("PONG");
            continue;
        }
        if (line == "QUIT") {
            reply("BYE");
            return 0;
        }

        constexpr std::string_view kScanPrefix = "SCAN ";
        if (line.rfind(kScanPrefix, 0) == 0) {
            const std::string_view arg = std::string_view(line).substr(kScanPrefix.size());
            std::uint32_t ifIndex = 0;
            if (!parseStrictIfIndex(arg, ifIndex)) {
                reply("ERR INVALID_IFINDEX");
                continue;
            }

            const auto now = std::chrono::steady_clock::now();
            const auto prevIt = lastScanTime.find(ifIndex);
            if (prevIt != lastScanTime.end() && (now - prevIt->second) < kMinInterval) {
                reply("ERR RATE_LIMITED");
                continue;
            }

            if (!scanner.ensureInitialized()) {
                reply("ERR NL80211_UNAVAILABLE");
                continue;
            }

            const int verifyRc = scanner.sendCommand(NL80211_CMD_GET_INTERFACE, ifIndex, false);
            if (verifyRc < 0) {
                reply("ERR NOT_WIRELESS");
                continue;
            }

            const int scanRc = scanner.sendCommand(NL80211_CMD_TRIGGER_SCAN, ifIndex, true);
            if (scanRc == 0) {
                lastScanTime[ifIndex] = now;
                reply("OK");
            } else if (scanRc == -NLE_BUSY || scanRc == -EBUSY) {
                reply("BUSY");
            } else if (scanRc == -NLE_PERM || scanRc == -EPERM || scanRc == -EACCES) {
                reply("ERR PERMISSION_DENIED");
            } else {
                reply("ERR NL_" + std::to_string(scanRc));
            }
            continue;
        }

        reply("ERR UNKNOWN_COMMAND");
    }

    return 0;
}
