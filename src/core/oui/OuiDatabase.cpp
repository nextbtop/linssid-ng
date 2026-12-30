// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/oui/OuiDatabase.hpp"

#include <QFile>
#include <algorithm>
#include <array>

static void initLinssidCoreResources() {
    Q_INIT_RESOURCE(linssid_ng_core_data);
}

namespace linssid_ng {

namespace {

int hexDigitValue(QChar ch) noexcept {
    const ushort code = ch.unicode();
    if (code >= u'0' && code <= u'9') {
        return static_cast<int>(code - u'0');
    }
    if (code >= u'A' && code <= u'F') {
        return static_cast<int>(code - u'A') + 10;
    }
    if (code >= u'a' && code <= u'f') {
        return static_cast<int>(code - u'a') + 10;
    }
    return -1;
}

bool isMacSeparator(QChar ch) noexcept {
    return ch == u':' || ch == u'-' || ch == u'.' || ch.isSpace();
}

std::optional<std::uint32_t> parseSixHexPrefix(QByteArrayView text) noexcept {
    if (text.size() < 6) {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    for (qsizetype i = 0; i < 6; ++i) {
        const auto byte = static_cast<unsigned char>(text[i]);
        int digit = -1;
        if (byte >= '0' && byte <= '9') {
            digit = static_cast<int>(byte - '0');
        } else if (byte >= 'A' && byte <= 'F') {
            digit = static_cast<int>(byte - 'A') + 10;
        } else if (byte >= 'a' && byte <= 'f') {
            digit = static_cast<int>(byte - 'a') + 10;
        } else {
            return std::nullopt;
        }
        value = (value << 4U) | static_cast<std::uint32_t>(digit);
    }
    return value;
}

} // namespace

const OuiDatabase& OuiDatabase::instance() {
    static const OuiDatabase db = [] {
        OuiDatabase loaded;
        loaded.loadFromResource();
        return loaded;
    }();
    return db;
}

bool OuiDatabase::loadFromResource(const QString& resourcePath) {
    initLinssidCoreResources();
    return loadFromFile(resourcePath);
}

bool OuiDatabase::loadFromFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray bytes = file.readAll();
    return loadFromBytes(bytes);
}

bool OuiDatabase::loadFromBytes(QByteArrayView data) {
    static const QByteArrayView kBase16Marker("(base 16)");
    std::vector<Entry> parsed;

    qsizetype pos = 0;
    const qsizetype total = data.size();
    while (pos < total) {
        qsizetype lineEnd = pos;
        while (lineEnd < total && data[lineEnd] != '\n') {
            ++lineEnd;
        }
        QByteArrayView line = data.sliced(pos, lineEnd - pos);
        pos = lineEnd + 1;

        if (!line.isEmpty() && line.back() == '\r') {
            line = line.first(line.size() - 1);
        }
        if (line.size() < 8) {
            continue;
        }

        const std::optional<std::uint32_t> prefix = parseSixHexPrefix(line.first(6));
        if (!prefix.has_value()) {
            continue;
        }

        QByteArrayView vendorBytes;
        if (line[6] == '\t') {
            vendorBytes = line.sliced(7);
        } else {
            const qsizetype markerPos = line.indexOf(kBase16Marker, 6);
            if (markerPos < 0) {
                continue;
            }
            vendorBytes = line.sliced(markerPos + kBase16Marker.size());
        }

        const QString vendor = QString::fromUtf8(vendorBytes).simplified();
        if (!vendor.isEmpty()) {
            parsed.push_back(Entry{
                .prefix = *prefix,
                .vendor = vendor,
            });
        }
    }

    if (parsed.empty()) {
        return false;
    }

    std::stable_sort(parsed.begin(), parsed.end(),
                     [](const Entry& a, const Entry& b) { return a.prefix < b.prefix; });

    std::vector<Entry> uniqueEntries;
    uniqueEntries.reserve(parsed.size());
    for (Entry& entry : parsed) {
        if (!uniqueEntries.empty() && uniqueEntries.back().prefix == entry.prefix) {
            uniqueEntries.back().vendor = std::move(entry.vendor);
        } else {
            uniqueEntries.push_back(std::move(entry));
        }
    }

    m_entries = std::move(uniqueEntries);
    return true;
}

std::size_t OuiDatabase::size() const noexcept {
    return m_entries.size();
}

QString OuiDatabase::lookup(QStringView macAddress) const {
    const std::optional<std::uint32_t> prefix = parseOuiPrefix(macAddress);
    if (!prefix.has_value() || m_entries.empty()) {
        return {};
    }

    const auto it =
        std::lower_bound(m_entries.cbegin(), m_entries.cend(), *prefix,
                         [](const Entry& entry, std::uint32_t key) { return entry.prefix < key; });
    if (it == m_entries.cend() || it->prefix != *prefix) {
        return {};
    }
    return it->vendor;
}

std::optional<std::uint32_t> OuiDatabase::parseOuiPrefix(QStringView macAddress) noexcept {
    std::uint32_t prefix = 0;
    int digitsParsed = 0;
    for (QChar ch : macAddress) {
        if (isMacSeparator(ch)) {
            continue;
        }
        const int digit = hexDigitValue(ch);
        if (digit < 0) {
            return std::nullopt;
        }
        prefix = (prefix << 4U) | static_cast<std::uint32_t>(digit);
        ++digitsParsed;
        if (digitsParsed == 6) {
            return prefix;
        }
    }
    return std::nullopt;
}

bool OuiDatabase::isLocallyAdministered(QStringView macAddress) noexcept {
    const std::optional<std::uint32_t> prefix = parseOuiPrefix(macAddress);
    if (!prefix.has_value()) {
        return false;
    }
    return ((*prefix >> 16U) & 0x02U) != 0U;
}

QString OuiDatabase::normalizeMac(QStringView macAddress) {
    std::array<char, 12> hex{};
    std::size_t count = 0;
    for (QChar ch : macAddress) {
        if (isMacSeparator(ch)) {
            continue;
        }
        const int digit = hexDigitValue(ch);
        if (digit < 0 || count >= hex.size()) {
            return {};
        }
        static constexpr std::array<char, 16> kHexDigits = {
            '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F',
        };
        hex[count] = kHexDigits[static_cast<std::size_t>(digit)];
        ++count;
    }

    if (count != hex.size()) {
        return {};
    }

    QString out;
    out.reserve(17);
    for (std::size_t i = 0; i < hex.size(); ++i) {
        if (i > 0 && (i % 2U) == 0U) {
            out.append(u':');
        }
        out.append(QLatin1Char(hex[i]));
    }
    return out;
}

} // namespace linssid_ng
