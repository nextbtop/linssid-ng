// SPDX-License-Identifier: GPL-3.0-or-later
#include "backend/Nl80211Reader.hpp"

#include "core/parser/IeParser.hpp"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QSocketNotifier>
#include <algorithm>
#include <array>
#include <filesystem>
#include <linux/nl80211.h>
#include <netlink/attr.h>
#include <netlink/errno.h>
#include <netlink/genl/ctrl.h>
#include <netlink/genl/genl.h>
#include <netlink/msg.h>
#include <netlink/netlink.h>
#include <netlink/socket.h>
#include <system_error>

namespace linssid_ng {

namespace {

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

using NlMsgPtr = std::unique_ptr<nl_msg, NlMsgDeleter>;
using NlCbPtr = std::unique_ptr<nl_cb, NlCbDeleter>;

template <typename Fn> void forEachNestedAttr(struct nlattr* nested, Fn&& fn) {
    if (nested == nullptr) {
        return;
    }
    int rem = nla_len(nested);
    auto* pos = static_cast<struct nlattr*>(nla_data(nested));
    while (nla_ok(pos, rem) != 0) {
        fn(pos);
        pos = nla_next(pos, &rem);
    }
}

struct genlmsghdr* getGenlHeader(nl_msg* msg) noexcept {
    return static_cast<struct genlmsghdr*>(nlmsg_data(nlmsg_hdr(msg)));
}

int nlErrorHandler(struct sockaddr_nl* /*nla*/, struct nlmsgerr* err, void* arg) {
    auto* ret = static_cast<int*>(arg);
    *ret = err->error;
    return NL_STOP;
}

int nlFinishHandler(struct nl_msg* /*msg*/, void* arg) {
    auto* ret = static_cast<int*>(arg);
    *ret = 0;
    return NL_SKIP;
}

int nlAckHandler(struct nl_msg* /*msg*/, void* arg) {
    auto* ret = static_cast<int*>(arg);
    *ret = 0;
    return NL_STOP;
}

bool sendAndReceiveDump(nl_sock* sock, int familyId, std::uint8_t cmd, int flags,
                        std::optional<std::uint32_t> ifIndex, bool splitWiphyDump,
                        int (*validCallback)(nl_msg*, void*), void* userData, QString* errorOut) {
    NlMsgPtr msg(nlmsg_alloc());
    if (!msg) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to allocate netlink message.");
        }
        return false;
    }

    if (genlmsg_put(msg.get(), NL_AUTO_PORT, NL_AUTO_SEQ, familyId, 0, flags, cmd, 0) == nullptr) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to construct nl80211 message header.");
        }
        return false;
    }

    if (ifIndex.has_value()) {
        if (nla_put_u32(msg.get(), NL80211_ATTR_IFINDEX, *ifIndex) < 0) {
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("Failed to encode NL80211_ATTR_IFINDEX.");
            }
            return false;
        }
    }

    if (splitWiphyDump) {
        if (nla_put_flag(msg.get(), NL80211_ATTR_SPLIT_WIPHY_DUMP) < 0) {
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("Failed to encode NL80211_ATTR_SPLIT_WIPHY_DUMP.");
            }
            return false;
        }
    }

    NlCbPtr cb(nl_cb_alloc(NL_CB_DEFAULT));
    if (!cb) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to allocate netlink callback object.");
        }
        return false;
    }

    int err = 1;
    nl_cb_set(cb.get(), NL_CB_VALID, NL_CB_CUSTOM, validCallback, userData);
    nl_cb_err(cb.get(), NL_CB_CUSTOM, nlErrorHandler, &err);
    nl_cb_set(cb.get(), NL_CB_FINISH, NL_CB_CUSTOM, nlFinishHandler, &err);
    nl_cb_set(cb.get(), NL_CB_ACK, NL_CB_CUSTOM, nlAckHandler, &err);

    const int sent = nl_send_auto(sock, msg.get());
    if (sent < 0) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("nl_send_auto failed: %1")
                            .arg(QString::fromLatin1(nl_geterror(sent)));
        }
        return false;
    }

    while (err > 0) {
        const int rc = nl_recvmsgs(sock, cb.get());
        if (rc < 0) {
            if (rc == -NLE_INTR) {
                continue;
            }
            if (errorOut != nullptr) {
                *errorOut = QStringLiteral("nl_recvmsgs failed: %1")
                                .arg(QString::fromLatin1(nl_geterror(rc)));
            }
            return false;
        }
    }

    if (err < 0) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("nl80211 command error: %1")
                            .arg(QString::fromLatin1(nl_geterror(err)));
        }
        return false;
    }

    return true;
}

QString resolveDriverName(const QString& ifName) {
    if (ifName.isEmpty()) {
        return {};
    }
    std::error_code ec;
    const std::filesystem::path driverLink =
        std::filesystem::path("/sys/class/net") / ifName.toStdString() / "device" / "driver";
    const std::filesystem::path target = std::filesystem::read_symlink(driverLink, ec);
    if (ec || target.empty()) {
        return {};
    }
    return QString::fromStdString(target.filename().string());
}

struct ParsedInterfaceEntry {
    InterfaceInfo info;
    std::optional<std::uint32_t> wiphyId;
};

struct WiphyBandFlags {
    bool supports24GHz = false;
    bool supports5GHz = false;
    bool supports6GHz = false;
};

int handleInterfaceMsg(nl_msg* msg, void* arg) {
    auto* list = static_cast<std::vector<ParsedInterfaceEntry>*>(arg);
    struct genlmsghdr* gnlh = getGenlHeader(msg);
    std::array<struct nlattr*, NL80211_ATTR_MAX + 1> tb{};
    if (nla_parse(tb.data(), NL80211_ATTR_MAX, genlmsg_attrdata(gnlh, 0), genlmsg_attrlen(gnlh, 0),
                  nullptr) < 0) {
        return NL_SKIP;
    }

    if (tb[NL80211_ATTR_IFINDEX] == nullptr || tb[NL80211_ATTR_IFNAME] == nullptr) {
        return NL_SKIP;
    }

    ParsedInterfaceEntry entry;
    entry.info.ifIndex = nla_get_u32(tb[NL80211_ATTR_IFINDEX]);
    entry.info.name = QString::fromUtf8(nla_get_string(tb[NL80211_ATTR_IFNAME]));
    entry.info.driver = resolveDriverName(entry.info.name);

    if (tb[NL80211_ATTR_MAC] != nullptr) {
        const auto* mac = static_cast<const std::uint8_t*>(nla_data(tb[NL80211_ATTR_MAC]));
        const auto macLen = static_cast<std::size_t>(std::max(0, nla_len(tb[NL80211_ATTR_MAC])));
        entry.info.macAddress = Nl80211Reader::formatMacBytes(mac, macLen);
    }

    if (tb[NL80211_ATTR_WIPHY] != nullptr) {
        entry.wiphyId = nla_get_u32(tb[NL80211_ATTR_WIPHY]);
    }

    list->push_back(std::move(entry));
    return NL_OK;
}

bool bandHasEnabledFrequency(struct nlattr* freqsAttr) {
    if (freqsAttr == nullptr) {
        return false;
    }
    bool foundEnabled = false;
    forEachNestedAttr(freqsAttr, [&foundEnabled](struct nlattr* freqAttr) {
        if (foundEnabled) {
            return;
        }
        std::array<struct nlattr*, NL80211_FREQUENCY_ATTR_MAX + 1> ftb{};
        if (nla_parse_nested(ftb.data(), NL80211_FREQUENCY_ATTR_MAX, freqAttr, nullptr) < 0) {
            return;
        }
        if (ftb[NL80211_FREQUENCY_ATTR_FREQ] != nullptr &&
            ftb[NL80211_FREQUENCY_ATTR_DISABLED] == nullptr) {
            foundEnabled = true;
        }
    });
    return foundEnabled;
}

int handleWiphyMsg(nl_msg* msg, void* arg) {
    auto* bandsMap = static_cast<QHash<std::uint32_t, WiphyBandFlags>*>(arg);
    struct genlmsghdr* gnlh = getGenlHeader(msg);
    std::array<struct nlattr*, NL80211_ATTR_MAX + 1> tb{};
    if (nla_parse(tb.data(), NL80211_ATTR_MAX, genlmsg_attrdata(gnlh, 0), genlmsg_attrlen(gnlh, 0),
                  nullptr) < 0) {
        return NL_SKIP;
    }

    if (tb[NL80211_ATTR_WIPHY] == nullptr || tb[NL80211_ATTR_WIPHY_BANDS] == nullptr) {
        return NL_OK;
    }

    const std::uint32_t wiphyId = nla_get_u32(tb[NL80211_ATTR_WIPHY]);
    WiphyBandFlags& flags = (*bandsMap)[wiphyId];

    forEachNestedAttr(tb[NL80211_ATTR_WIPHY_BANDS], [&flags](struct nlattr* bandAttr) {
        const int bandType = nla_type(bandAttr);
        std::array<struct nlattr*, NL80211_BAND_ATTR_MAX + 1> btb{};
        if (nla_parse_nested(btb.data(), NL80211_BAND_ATTR_MAX, bandAttr, nullptr) < 0) {
            return;
        }
        if (!bandHasEnabledFrequency(btb[NL80211_BAND_ATTR_FREQS])) {
            return;
        }
        if (bandType == NL80211_BAND_2GHZ) {
            flags.supports24GHz = true;
        } else if (bandType == NL80211_BAND_5GHZ) {
            flags.supports5GHz = true;
        } else if (bandType == NL80211_BAND_6GHZ) {
            flags.supports6GHz = true;
        }
    });

    return NL_OK;
}

std::array<struct nla_policy, NL80211_BSS_MAX + 1> makeBssPolicy() noexcept {
    std::array<struct nla_policy, NL80211_BSS_MAX + 1> policy{};
    policy[NL80211_BSS_TSF].type = NLA_U64;
    policy[NL80211_BSS_FREQUENCY].type = NLA_U32;
    policy[NL80211_BSS_BSSID].type = NLA_UNSPEC;
    policy[NL80211_BSS_BEACON_INTERVAL].type = NLA_U16;
    policy[NL80211_BSS_CAPABILITY].type = NLA_U16;
    policy[NL80211_BSS_INFORMATION_ELEMENTS].type = NLA_UNSPEC;
    policy[NL80211_BSS_BEACON_IES].type = NLA_UNSPEC;
    policy[NL80211_BSS_SIGNAL_MBM].type = NLA_U32;
    policy[NL80211_BSS_SEEN_MS_AGO].type = NLA_U32;
    policy[NL80211_BSS_STATUS].type = NLA_U32;
    return policy;
}

struct ScanCallbackContext {
    const OuiDatabase* ouiDb = nullptr;
    qint64 timestampMs = 0;
    std::vector<AccessPoint> accessPoints;
};

int handleScanMsg(nl_msg* msg, void* arg) {
    auto* ctx = static_cast<ScanCallbackContext*>(arg);
    struct genlmsghdr* gnlh = getGenlHeader(msg);
    std::array<struct nlattr*, NL80211_ATTR_MAX + 1> tb{};
    if (nla_parse(tb.data(), NL80211_ATTR_MAX, genlmsg_attrdata(gnlh, 0), genlmsg_attrlen(gnlh, 0),
                  nullptr) < 0) {
        return NL_SKIP;
    }

    if (tb[NL80211_ATTR_BSS] == nullptr) {
        return NL_SKIP;
    }

    static const auto kBssPolicy = makeBssPolicy();
    std::array<struct nlattr*, NL80211_BSS_MAX + 1> bss{};
    if (nla_parse_nested(bss.data(), NL80211_BSS_MAX, tb[NL80211_ATTR_BSS],
                         const_cast<struct nla_policy*>(kBssPolicy.data())) < 0) {
        return NL_SKIP;
    }

    if (bss[NL80211_BSS_BSSID] == nullptr) {
        return NL_SKIP;
    }

    RawBssInput rawInput;
    rawInput.timestampMs = ctx->timestampMs;

    const auto* bssidBytes = static_cast<const std::uint8_t*>(nla_data(bss[NL80211_BSS_BSSID]));
    const auto bssidLen = static_cast<std::size_t>(std::max(0, nla_len(bss[NL80211_BSS_BSSID])));
    rawInput.bssid = Nl80211Reader::formatMacBytes(bssidBytes, bssidLen);

    if (bss[NL80211_BSS_FREQUENCY] != nullptr) {
        rawInput.frequencyMHz = static_cast<int>(nla_get_u32(bss[NL80211_BSS_FREQUENCY]));
    }
    if (bss[NL80211_BSS_SIGNAL_MBM] != nullptr) {
        const auto mbm = static_cast<std::int32_t>(nla_get_u32(bss[NL80211_BSS_SIGNAL_MBM]));
        rawInput.signalDbm = static_cast<double>(mbm) / 100.0;
    }
    if (bss[NL80211_BSS_CAPABILITY] != nullptr) {
        rawInput.capabilityInfo = nla_get_u16(bss[NL80211_BSS_CAPABILITY]);
    }
    if (bss[NL80211_BSS_BEACON_INTERVAL] != nullptr) {
        rawInput.beaconIntervalTu = nla_get_u16(bss[NL80211_BSS_BEACON_INTERVAL]);
    }
    if (bss[NL80211_BSS_TSF] != nullptr) {
        rawInput.tsfUsec = nla_get_u64(bss[NL80211_BSS_TSF]);
    }
    if (bss[NL80211_BSS_SEEN_MS_AGO] != nullptr) {
        rawInput.seenMsAgo = nla_get_u32(bss[NL80211_BSS_SEEN_MS_AGO]);
    }
    if (bss[NL80211_BSS_STATUS] != nullptr) {
        const std::uint32_t status = nla_get_u32(bss[NL80211_BSS_STATUS]);
        rawInput.connected =
            (status == NL80211_BSS_STATUS_ASSOCIATED || status == NL80211_BSS_STATUS_IBSS_JOINED);
    }

    QByteArray infoIes;
    if (bss[NL80211_BSS_INFORMATION_ELEMENTS] != nullptr) {
        infoIes =
            QByteArray(static_cast<const char*>(nla_data(bss[NL80211_BSS_INFORMATION_ELEMENTS])),
                       nla_len(bss[NL80211_BSS_INFORMATION_ELEMENTS]));
    }
    QByteArray beaconIes;
    if (bss[NL80211_BSS_BEACON_IES] != nullptr) {
        beaconIes = QByteArray(static_cast<const char*>(nla_data(bss[NL80211_BSS_BEACON_IES])),
                               nla_len(bss[NL80211_BSS_BEACON_IES]));
    }
    rawInput.rawIes = Nl80211Reader::mergeIeBlobs(infoIes, beaconIes);

    ctx->accessPoints.push_back(parseBss(rawInput, ctx->ouiDb));
    return NL_OK;
}

std::uint64_t ieDedupKey(std::uint8_t id, const QByteArray& payload) noexcept {
    if (id == 255U && !payload.isEmpty()) {
        const auto extId = static_cast<std::uint8_t>(payload[0]);
        return (std::uint64_t{1} << 40U) | (static_cast<std::uint64_t>(id) << 32U) | extId;
    }
    if (id == 221U && payload.size() >= 4) {
        const std::uint64_t sig =
            (static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[0])) << 24U) |
            (static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[1])) << 16U) |
            (static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[2])) << 8U) |
            static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[3]));
        return (std::uint64_t{2} << 40U) | sig;
    }
    return static_cast<std::uint64_t>(id);
}

struct EventCallbackContext {
    std::vector<std::uint32_t> newScanIfIndices;
    std::vector<std::uint32_t> abortedIfIndices;
};

int handleEventMsg(nl_msg* msg, void* arg) {
    auto* ctx = static_cast<EventCallbackContext*>(arg);
    struct genlmsghdr* gnlh = getGenlHeader(msg);
    if (gnlh->cmd != NL80211_CMD_NEW_SCAN_RESULTS && gnlh->cmd != NL80211_CMD_SCAN_ABORTED) {
        return NL_SKIP;
    }

    std::array<struct nlattr*, NL80211_ATTR_MAX + 1> tb{};
    if (nla_parse(tb.data(), NL80211_ATTR_MAX, genlmsg_attrdata(gnlh, 0), genlmsg_attrlen(gnlh, 0),
                  nullptr) < 0) {
        return NL_SKIP;
    }

    std::uint32_t ifIndex = 0;
    if (tb[NL80211_ATTR_IFINDEX] != nullptr) {
        ifIndex = nla_get_u32(tb[NL80211_ATTR_IFINDEX]);
    }
    if (gnlh->cmd == NL80211_CMD_NEW_SCAN_RESULTS) {
        ctx->newScanIfIndices.push_back(ifIndex);
    } else {
        ctx->abortedIfIndices.push_back(ifIndex);
    }
    return NL_OK;
}

} // namespace

void NlSockDeleter::operator()(nl_sock* sock) const noexcept {
    if (sock != nullptr) {
        nl_socket_free(sock);
    }
}

Nl80211Reader::Nl80211Reader(const OuiDatabase* ouiDb, QObject* parent)
    : QObject(parent), m_ouiDb(ouiDb) {}

Nl80211Reader::~Nl80211Reader() = default;

bool Nl80211Reader::initialize(QString* errorOut) {
    if (isAvailable()) {
        return true;
    }

    std::unique_ptr<nl_sock, NlSockDeleter> sock(nl_socket_alloc());
    if (!sock) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Failed to allocate libnl command socket.");
        }
        return false;
    }

    const int connRc = genl_connect(sock.get());
    if (connRc < 0) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("genl_connect failed: %1")
                            .arg(QString::fromLatin1(nl_geterror(connRc)));
        }
        return false;
    }

    const int familyId = genl_ctrl_resolve(sock.get(), "nl80211");
    if (familyId < 0) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("nl80211 family is unavailable: %1")
                            .arg(QString::fromLatin1(nl_geterror(familyId)));
        }
        return false;
    }

    m_cmdSock = std::move(sock);
    m_familyId = familyId;

    // Event watcher is optional; keep command socket usable even if multicast setup fails.
    setupEventWatcher();
    return true;
}

bool Nl80211Reader::setupEventWatcher() {
    std::unique_ptr<nl_sock, NlSockDeleter> sock(nl_socket_alloc());
    if (!sock) {
        return false;
    }
    if (genl_connect(sock.get()) < 0) {
        return false;
    }
    const int grpId = genl_ctrl_resolve_grp(sock.get(), "nl80211", NL80211_MULTICAST_GROUP_SCAN);
    if (grpId < 0) {
        return false;
    }
    if (nl_socket_add_membership(sock.get(), grpId) < 0) {
        return false;
    }
    nl_socket_disable_seq_check(sock.get());
    if (nl_socket_set_nonblocking(sock.get()) < 0) {
        return false;
    }

    const int fd = nl_socket_get_fd(sock.get());
    if (fd < 0) {
        return false;
    }

    m_eventSock = std::move(sock);
    delete m_eventNotifier;
    m_eventNotifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_eventNotifier, &QSocketNotifier::activated, this,
            &Nl80211Reader::handleEventSocketReadable);
    return true;
}

bool Nl80211Reader::isAvailable() const noexcept {
    return m_cmdSock != nullptr && m_familyId >= 0;
}

bool Nl80211Reader::hasEventWatcher() const noexcept {
    return m_eventSock != nullptr && m_eventNotifier != nullptr;
}

std::vector<InterfaceInfo> Nl80211Reader::listInterfaces(QString* errorOut) const {
    if (!isAvailable()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Nl80211Reader is not initialized.");
        }
        return {};
    }

    std::vector<ParsedInterfaceEntry> rawEntries;
    if (!sendAndReceiveDump(m_cmdSock.get(), m_familyId, NL80211_CMD_GET_INTERFACE, NLM_F_DUMP,
                            std::nullopt, false, handleInterfaceMsg, &rawEntries, errorOut)) {
        return {};
    }

    QHash<std::uint32_t, WiphyBandFlags> wiphyBands;
    sendAndReceiveDump(m_cmdSock.get(), m_familyId, NL80211_CMD_GET_WIPHY, NLM_F_DUMP, std::nullopt,
                       true, handleWiphyMsg, &wiphyBands, nullptr);

    std::vector<InterfaceInfo> result;
    result.reserve(rawEntries.size());
    for (ParsedInterfaceEntry& entry : rawEntries) {
        if (entry.wiphyId.has_value()) {
            const auto it = wiphyBands.constFind(*entry.wiphyId);
            if (it != wiphyBands.cend()) {
                entry.info.supports24GHz = it->supports24GHz;
                entry.info.supports5GHz = it->supports5GHz;
                entry.info.supports6GHz = it->supports6GHz;
            }
        }
        result.push_back(std::move(entry.info));
    }

    std::sort(result.begin(), result.end(),
              [](const InterfaceInfo& a, const InterfaceInfo& b) { return a.name < b.name; });
    return result;
}

std::optional<ScanSnapshot> Nl80211Reader::readScanCache(std::uint32_t ifIndex,
                                                         const QString& interfaceName,
                                                         const QString& backendLabel,
                                                         QString* errorOut) const {
    if (!isAvailable()) {
        if (errorOut != nullptr) {
            *errorOut = QStringLiteral("Nl80211Reader is not initialized.");
        }
        return std::nullopt;
    }

    ScanCallbackContext ctx;
    ctx.ouiDb = m_ouiDb;
    ctx.timestampMs = QDateTime::currentMSecsSinceEpoch();

    if (!sendAndReceiveDump(m_cmdSock.get(), m_familyId, NL80211_CMD_GET_SCAN, NLM_F_DUMP, ifIndex,
                            false, handleScanMsg, &ctx, errorOut)) {
        return std::nullopt;
    }

    ScanSnapshot snapshot;
    snapshot.timestampMs = ctx.timestampMs;
    snapshot.interfaceName = interfaceName;
    snapshot.backendName = backendLabel;
    snapshot.accessPoints = std::move(ctx.accessPoints);
    return snapshot;
}

QByteArray Nl80211Reader::mergeIeBlobs(const QByteArray& primaryIes, const QByteArray& beaconIes) {
    if (beaconIes.isEmpty()) {
        return primaryIes;
    }
    if (primaryIes.isEmpty()) {
        return beaconIes;
    }

    QByteArray merged;
    merged.reserve(primaryIes.size() + beaconIes.size());
    QSet<std::uint64_t> seenKeys;

    auto appendValidTlvs = [&](const QByteArray& src, bool deduplicate) {
        qsizetype pos = 0;
        while (pos + 2 <= src.size()) {
            const auto id = static_cast<std::uint8_t>(src[pos]);
            const auto len = static_cast<qsizetype>(static_cast<std::uint8_t>(src[pos + 1]));
            if (pos + 2 + len > src.size()) {
                break;
            }
            const QByteArray payload = src.mid(pos + 2, len);
            const std::uint64_t key = ieDedupKey(id, payload);
            const bool isVendor = (id == 221U && payload.size() < 4);
            if (!deduplicate || isVendor || !seenKeys.contains(key)) {
                merged.append(src.mid(pos, 2 + len));
                if (!isVendor) {
                    seenKeys.insert(key);
                }
            }
            pos += 2 + len;
        }
    };

    appendValidTlvs(primaryIes, false);
    appendValidTlvs(beaconIes, true);
    return merged;
}

QString Nl80211Reader::formatMacBytes(const std::uint8_t* bytes, std::size_t len) {
    if (bytes == nullptr || len != 6U) {
        return {};
    }
    return QStringLiteral("%1:%2:%3:%4:%5:%6")
        .arg(bytes[0], 2, 16, QLatin1Char('0'))
        .arg(bytes[1], 2, 16, QLatin1Char('0'))
        .arg(bytes[2], 2, 16, QLatin1Char('0'))
        .arg(bytes[3], 2, 16, QLatin1Char('0'))
        .arg(bytes[4], 2, 16, QLatin1Char('0'))
        .arg(bytes[5], 2, 16, QLatin1Char('0'))
        .toUpper();
}

void Nl80211Reader::handleEventSocketReadable() {
    if (!m_eventSock) {
        return;
    }

    EventCallbackContext ctx;
    NlCbPtr cb(nl_cb_alloc(NL_CB_DEFAULT));
    if (!cb) {
        return;
    }
    nl_cb_set(cb.get(), NL_CB_VALID, NL_CB_CUSTOM, handleEventMsg, &ctx);

    while (true) {
        const int rc = nl_recvmsgs(m_eventSock.get(), cb.get());
        if (rc == -NLE_AGAIN || rc < 0) {
            break;
        }
    }

    for (std::uint32_t ifIndex : ctx.newScanIfIndices) {
        emit scanResultsAvailable(ifIndex);
    }
    for (std::uint32_t ifIndex : ctx.abortedIfIndices) {
        emit scanAborted(ifIndex);
    }
}

} // namespace linssid_ng
