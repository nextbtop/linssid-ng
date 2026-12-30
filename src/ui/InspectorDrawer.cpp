// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/InspectorDrawer.hpp"

#include "core/parser/IeParser.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFont>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace linssid_ng {

namespace {

QLabel* makeValueLabel(QWidget* parent, bool selectable = true) {
    auto* label = new QLabel(QStringLiteral("-"), parent);
    label->setWordWrap(true);
    if (selectable) {
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    return label;
}

QString formatHexSpaced(const QByteArray& bytes, int maxBytes = 0) {
    const qsizetype limit =
        (maxBytes > 0 && maxBytes < bytes.size()) ? static_cast<qsizetype>(maxBytes) : bytes.size();
    QStringList parts;
    parts.reserve(limit);
    for (qsizetype i = 0; i < limit; ++i) {
        parts.append(QStringLiteral("%1")
                         .arg(static_cast<std::uint8_t>(bytes[i]), 2, 16, QLatin1Char('0'))
                         .toUpper());
    }
    QString text = parts.join(u' ');
    if (limit < bytes.size()) {
        text.append(QStringLiteral(" ..."));
    }
    return text;
}

} // namespace

InspectorDrawer::InspectorDrawer(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(300);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto* headerFrame = new QFrame(this);
    headerFrame->setFrameShape(QFrame::StyledPanel);
    auto* headerLayout = new QHBoxLayout(headerFrame);
    headerLayout->setContentsMargins(10, 6, 6, 6);

    auto* titleLabel = new QLabel(tr("AP Inspector"), headerFrame);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    headerLayout->addWidget(titleLabel, 1);

    auto* closeBtn = new QToolButton(headerFrame);
    closeBtn->setText(QStringLiteral("×"));
    closeBtn->setToolTip(tr("Hide AP Inspector (Ctrl+I)"));
    closeBtn->setAutoRaise(true);
    connect(closeBtn, &QToolButton::clicked, this, &InspectorDrawer::closeRequested);
    headerLayout->addWidget(closeBtn);
    outerLayout->addWidget(headerFrame);

    m_stack = new QStackedWidget(this);
    outerLayout->addWidget(m_stack, 1);

    auto* emptyLabel =
        new QLabel(tr("Select an access point to inspect radio capabilities, security details, "
                      "and raw 802.11 Information Elements."),
                   m_stack);
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLabel->setWordWrap(true);
    emptyLabel->setContentsMargins(20, 20, 20, 20);
    m_stack->addWidget(emptyLabel);

    auto* scrollArea = new QScrollArea(m_stack);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* content = new QWidget(scrollArea);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(10, 10, 10, 10);
    contentLayout->setSpacing(10);

    // Identity header
    auto* idGroup = new QGroupBox(tr("Identity"), content);
    auto* idLayout = new QVBoxLayout(idGroup);
    m_ssidLabel = new QLabel(QStringLiteral("-"), idGroup);
    QFont ssidFont = m_ssidLabel->font();
    ssidFont.setBold(true);
    ssidFont.setPointSize(ssidFont.pointSize() + 2);
    m_ssidLabel->setFont(ssidFont);
    m_ssidLabel->setWordWrap(true);
    m_ssidLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    idLayout->addWidget(m_ssidLabel);

    m_badgesLabel = new QLabel(idGroup);
    m_badgesLabel->setWordWrap(true);
    idLayout->addWidget(m_badgesLabel);

    auto* bssidRow = new QHBoxLayout();
    m_bssidLabel = makeValueLabel(idGroup);
    m_bssidLabel->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    bssidRow->addWidget(m_bssidLabel, 1);
    m_copyBssidBtn = new QPushButton(tr("Copy"), idGroup);
    m_copyBssidBtn->setMaximumWidth(64);
    connect(m_copyBssidBtn, &QPushButton::clicked, this, [this]() {
        if (!m_inspectedBssid.isEmpty()) {
            QApplication::clipboard()->setText(m_inspectedBssid);
        }
    });
    bssidRow->addWidget(m_copyBssidBtn);
    idLayout->addLayout(bssidRow);

    m_vendorLabel = makeValueLabel(idGroup);
    idLayout->addWidget(m_vendorLabel);

    m_routerModelLabel = makeValueLabel(idGroup);
    m_routerModelLabel->setVisible(false);
    idLayout->addWidget(m_routerModelLabel);

    m_routerNameLabel = makeValueLabel(idGroup);
    m_routerNameLabel->setVisible(false);
    idLayout->addWidget(m_routerNameLabel);

    m_signalSummaryLabel = makeValueLabel(idGroup);
    idLayout->addWidget(m_signalSummaryLabel);
    contentLayout->addWidget(idGroup);

    // Radio & PHY
    auto* radioGroup = new QGroupBox(tr("Radio && PHY"), content);
    auto* radioForm = new QFormLayout(radioGroup);
    m_bandVal = makeValueLabel(radioGroup);
    m_channelWidthVal = makeValueLabel(radioGroup);
    m_freqVal = makeValueLabel(radioGroup);
    m_spanVal = makeValueLabel(radioGroup);
    m_standardVal = makeValueLabel(radioGroup);
    m_streamsVal = makeValueLabel(radioGroup);
    m_maxRateVal = makeValueLabel(radioGroup);
    m_flagsVal = makeValueLabel(radioGroup);
    m_countryVal = makeValueLabel(radioGroup);
    m_beaconVal = makeValueLabel(radioGroup);
    m_tsfVal = makeValueLabel(radioGroup);

    radioForm->addRow(tr("Band:"), m_bandVal);
    radioForm->addRow(tr("Channel / Width:"), m_channelWidthVal);
    radioForm->addRow(tr("Frequency:"), m_freqVal);
    radioForm->addRow(tr("Spectrum Span:"), m_spanVal);
    radioForm->addRow(tr("Standard:"), m_standardVal);
    radioForm->addRow(tr("Spatial Streams:"), m_streamsVal);
    radioForm->addRow(tr("Max PHY Rate:"), m_maxRateVal);
    radioForm->addRow(tr("Channel Flags:"), m_flagsVal);
    radioForm->addRow(tr("Country:"), m_countryVal);
    radioForm->addRow(tr("Beacon Interval:"), m_beaconVal);
    radioForm->addRow(tr("TSF:"), m_tsfVal);
    contentLayout->addWidget(radioGroup);

    // Security
    auto* secGroup = new QGroupBox(tr("Security"), content);
    auto* secForm = new QFormLayout(secGroup);
    m_secSummaryVal = makeValueLabel(secGroup);
    m_akmVal = makeValueLabel(secGroup);
    m_pairwiseVal = makeValueLabel(secGroup);
    m_groupVal = makeValueLabel(secGroup);
    m_pmfVal = makeValueLabel(secGroup);
    m_h2eVal = makeValueLabel(secGroup);
    m_oweTransVal = makeValueLabel(secGroup);
    m_wpsVal = makeValueLabel(secGroup);

    secForm->addRow(tr("Summary:"), m_secSummaryVal);
    secForm->addRow(tr("AKM Suites:"), m_akmVal);
    secForm->addRow(tr("Pairwise:"), m_pairwiseVal);
    secForm->addRow(tr("Group Cipher:"), m_groupVal);
    secForm->addRow(tr("PMF (802.11w):"), m_pmfVal);
    secForm->addRow(tr("SAE H2E:"), m_h2eVal);
    secForm->addRow(tr("OWE Transition:"), m_oweTransVal);
    secForm->addRow(tr("WPS:"), m_wpsVal);
    contentLayout->addWidget(secGroup);

    // BSS Load
    auto* loadGroup = new QGroupBox(tr("BSS Load"), content);
    auto* loadForm = new QFormLayout(loadGroup);
    m_stationsVal = makeValueLabel(loadGroup);
    m_utilizationBar = new QProgressBar(loadGroup);
    m_utilizationBar->setRange(0, 100);
    m_utilizationBar->setFormat(QStringLiteral("%p%"));
    m_admissionVal = makeValueLabel(loadGroup);

    loadForm->addRow(tr("Stations:"), m_stationsVal);
    loadForm->addRow(tr("Channel Util:"), m_utilizationBar);
    loadForm->addRow(tr("Admission Cap:"), m_admissionVal);
    contentLayout->addWidget(loadGroup);

    // Raw 802.11 Information Elements
    auto* ieGroup = new QGroupBox(tr("Raw 802.11 Information Elements"), content);
    auto* ieLayout = new QVBoxLayout(ieGroup);
    m_rawIeTree = new QTreeWidget(ieGroup);
    m_rawIeTree->setColumnCount(4);
    m_rawIeTree->setHeaderLabels({tr("ID"), tr("Element"), tr("Len"), tr("Hex")});
    m_rawIeTree->setRootIsDecorated(true);
    m_rawIeTree->setAlternatingRowColors(true);
    m_rawIeTree->setMinimumHeight(200);
    m_rawIeTree->header()->setStretchLastSection(true);
    m_rawIeTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_rawIeTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_rawIeTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    ieLayout->addWidget(m_rawIeTree);
    contentLayout->addWidget(ieGroup);

    contentLayout->addStretch(1);
    scrollArea->setWidget(content);
    m_stack->addWidget(scrollArea);
    m_stack->setCurrentIndex(0);
}

void InspectorDrawer::setAccessPoint(const TrackedAccessPoint& tracked) {
    const AccessPoint& ap = tracked.ap;
    m_inspectedBssid = ap.bssid;

    m_ssidLabel->setText(ap.displaySsid());
    QStringList badges;
    if (ap.connected) {
        badges.append(tr("Connected"));
    }
    if (ap.isHidden || ap.ssid.isEmpty()) {
        badges.append(tr("Hidden"));
    }
    if (tracked.stale) {
        badges.append(tr("Stale (%1 missed)").arg(tracked.missedScans));
    }
    m_badgesLabel->setVisible(!badges.isEmpty());
    m_badgesLabel->setText(badges.join(QStringLiteral(" · ")));

    m_bssidLabel->setText(ap.bssid);
    if (!ap.vendor.isEmpty()) {
        m_vendorLabel->setText(ap.vendor);
    } else if (ap.locallyAdministeredMac) {
        m_vendorLabel->setText(tr("Private / Locally Administered MAC"));
    } else {
        m_vendorLabel->setText(tr("Unknown vendor"));
    }

    if (!ap.routerModel.isEmpty()) {
        QString modelText = tr("Model: %1").arg(ap.routerModel);
        if (!ap.wpsModelNumber.isEmpty() && ap.wpsModelNumber != ap.routerModel) {
            modelText.append(QStringLiteral(" (%1)").arg(ap.wpsModelNumber));
        }
        if (!ap.wpsManufacturer.isEmpty() &&
            !ap.vendor.contains(ap.wpsManufacturer, Qt::CaseInsensitive)) {
            modelText.append(QStringLiteral(" · %1").arg(ap.wpsManufacturer));
        }
        m_routerModelLabel->setText(modelText);
        m_routerModelLabel->setVisible(true);
    } else {
        m_routerModelLabel->clear();
        m_routerModelLabel->setVisible(false);
    }

    if (!ap.routerName.isEmpty()) {
        m_routerNameLabel->setText(tr("Router Name: %1").arg(ap.routerName));
        m_routerNameLabel->setVisible(true);
    } else {
        m_routerNameLabel->clear();
        m_routerNameLabel->setVisible(false);
    }

    m_signalSummaryLabel->setText(tr("Signal: %1 dBm  (min %2 / max %3 dBm)")
                                      .arg(QString::number(ap.signalDbm, 'f', 1),
                                           QString::number(tracked.minSignalDbm, 'f', 1),
                                           QString::number(tracked.maxSignalDbm, 'f', 1)));

    // Radio & PHY
    m_bandVal->setText(bandToString(ap.band));
    const QString widthText = channelWidthToString(ap.channelWidth);
    m_channelWidthVal->setText(QStringLiteral("Ch %1 (%2)").arg(ap.channel).arg(widthText));
    m_freqVal->setText(
        ap.centerFreq1MHz > 0 && ap.centerFreq1MHz != ap.frequencyMHz
            ? QStringLiteral("%1 MHz (center %2 MHz)").arg(ap.frequencyMHz).arg(ap.centerFreq1MHz)
            : QStringLiteral("%1 MHz").arg(ap.frequencyMHz));

    const FrequencyRange primSpan = ap.primaryFrequencyRange();
    QString spanText = primSpan.isValid()
                           ? QStringLiteral("%1–%2 MHz").arg(primSpan.lowMHz).arg(primSpan.highMHz)
                           : QStringLiteral("-");
    const auto secSpan = computeSecondarySpan(ap.centerFreq2MHz, ap.channelWidth);
    if (secSpan.has_value()) {
        spanText.append(QStringLiteral(" + %1–%2 MHz").arg(secSpan->lowMHz).arg(secSpan->highMHz));
    }
    m_spanVal->setText(spanText);

    m_standardVal->setText(wifiStandardDetailedString(ap.standard));
    m_streamsVal->setText(ap.spatialStreams > 0 ? QStringLiteral("%1x%1").arg(ap.spatialStreams)
                                                : QStringLiteral("-"));
    m_maxRateVal->setText(ap.maxPhyRateMbps > 0.0 ? QStringLiteral("%1 Mbps").arg(
                                                        QString::number(ap.maxPhyRateMbps, 'f', 1))
                                                  : QStringLiteral("-"));

    QStringList flags;
    if (ap.isDfs) {
        flags.append(tr("DFS"));
    }
    if (ap.isPsc) {
        flags.append(tr("6 GHz PSC"));
    }
    m_flagsVal->setText(flags.isEmpty() ? tr("None") : flags.join(QStringLiteral(", ")));
    m_countryVal->setText(ap.countryCode.isEmpty() ? QStringLiteral("-") : ap.countryCode);
    m_beaconVal->setText(
        ap.beaconIntervalTu > 0
            ? QStringLiteral("%1 TU (%2 ms)")
                  .arg(ap.beaconIntervalTu)
                  .arg(QString::number(static_cast<double>(ap.beaconIntervalTu) * 1.024, 'f', 1))
            : QStringLiteral("-"));
    m_tsfVal->setText(ap.tsfUsec > 0 ? QStringLiteral("%1 µs").arg(ap.tsfUsec)
                                     : QStringLiteral("-"));

    // Security
    const SecurityInfo& sec = ap.security;
    m_secSummaryVal->setText(sec.summary());
    m_akmVal->setText(sec.akmSuites.isEmpty() ? QStringLiteral("-")
                                              : sec.akmSuites.join(QStringLiteral(", ")));
    m_pairwiseVal->setText(sec.pairwiseCiphers.isEmpty()
                               ? QStringLiteral("-")
                               : sec.pairwiseCiphers.join(QStringLiteral(", ")));
    m_groupVal->setText(sec.groupCipher.isEmpty() ? QStringLiteral("-") : sec.groupCipher);
    m_pmfVal->setText(sec.pmfRequired ? tr("Required")
                                      : (sec.pmfCapable ? tr("Capable") : tr("Not advertised")));
    m_h2eVal->setText(sec.saeH2e ? tr("Supported") : tr("No"));
    m_oweTransVal->setText(sec.hasOweTransition ? tr("Yes") : tr("No"));
    m_wpsVal->setText(sec.hasWps ? tr("Advertised") : tr("No"));

    // BSS Load
    if (ap.bssLoad.present) {
        m_stationsVal->setText(QString::number(ap.bssLoad.stationCount));
        const int utilPct = static_cast<int>(ap.bssLoad.channelUtilizationPercent() + 0.5);
        m_utilizationBar->setEnabled(true);
        m_utilizationBar->setValue(utilPct);
        m_utilizationBar->setFormat(QStringLiteral("%1%").arg(
            QString::number(ap.bssLoad.channelUtilizationPercent(), 'f', 1)));
        m_admissionVal->setText(QString::number(ap.bssLoad.availableAdmissionCapacity));
    } else {
        m_stationsVal->setText(tr("Not advertised by AP"));
        m_utilizationBar->setEnabled(false);
        m_utilizationBar->setValue(0);
        m_utilizationBar->setFormat(tr("N/A"));
        m_admissionVal->setText(tr("-"));
    }

    // Raw IEs
    m_rawIeTree->clear();
    const QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    for (const RawInformationElement& ie : ap.rawIes) {
        const QString idText = ie.extId.has_value()
                                   ? QStringLiteral("%1 / %2").arg(ie.id).arg(*ie.extId)
                                   : QString::number(ie.id);
        const QString nameText = ieElementName(ie.id, ie.extId);
        const QString lenText = QString::number(ie.payload.size());
        const QString previewHex = formatHexSpaced(ie.payload, 8);

        auto* item = new QTreeWidgetItem(m_rawIeTree, {idText, nameText, lenText, previewHex});
        item->setFont(3, monoFont);

        if (!ie.payload.isEmpty()) {
            auto* detail = new QTreeWidgetItem(
                item, {QString(), QString(), QString(), formatHexSpaced(ie.payload, 0)});
            detail->setFont(3, monoFont);
        }
    }

    m_stack->setCurrentIndex(1);
}

void InspectorDrawer::clearSelection() {
    m_inspectedBssid.clear();
    m_rawIeTree->clear();
    m_stack->setCurrentIndex(0);
}

QString InspectorDrawer::inspectedBssid() const {
    return m_inspectedBssid;
}

QLabel* InspectorDrawer::ssidLabel() const noexcept {
    return m_ssidLabel;
}

QLabel* InspectorDrawer::bssidLabel() const noexcept {
    return m_bssidLabel;
}

QLabel* InspectorDrawer::routerModelLabel() const noexcept {
    return m_routerModelLabel;
}

QLabel* InspectorDrawer::routerNameLabel() const noexcept {
    return m_routerNameLabel;
}

QTreeWidget* InspectorDrawer::rawIeTree() const noexcept {
    return m_rawIeTree;
}

QLabel* InspectorDrawer::standardValueLabel() const noexcept {
    return m_standardVal;
}

QLabel* InspectorDrawer::channelWidthValueLabel() const noexcept {
    return m_channelWidthVal;
}

QLabel* InspectorDrawer::stationsValueLabel() const noexcept {
    return m_stationsVal;
}

} // namespace linssid_ng
