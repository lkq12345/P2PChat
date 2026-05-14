#include "P2PChatWidget.h"
#include "ui_P2PChatWidget.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>

// ============================================================
// 构造：初始化 UI、创建管理器、统一连接信号、启动服务
// ============================================================
P2PChatWidget::P2PChatWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::P2PChatWidget)
    , m_manager(new ConnectionManager(12345, this))
{
    ui->setupUi(this);
    setWindowTitle("P2P TCP Chat");

    // 日志区只读
    ui->textEdit_Log->setReadOnly(true);

    initConnect();

    // 启动 TCP 监听
    m_manager->startServer();
}

P2PChatWidget::~P2PChatWidget()
{
    delete ui;
}

// ============================================================
// initConnect — 统一管理所有信号连接
// ============================================================
void P2PChatWidget::initConnect()
{
    // ---------- UI 控件信号 -> 处理槽函数 ----------
    connect(ui->Btn_SendText, &QPushButton::clicked,
            this, &P2PChatWidget::onSendText);
    connect(ui->Btn_SelectFile, &QPushButton::clicked,
            this, &P2PChatWidget::onSelectFile);
    connect(ui->Btn_SendFile, &QPushButton::clicked,
            this, &P2PChatWidget::onSendFile);
    // 文本框按回车直接发送
    connect(ui->lineEdit_Text, &QLineEdit::returnPressed,
            this, &P2PChatWidget::onSendText);

    // ---------- ConnectionManager 信号 -> 处理槽函数 ----------
    connect(m_manager, &ConnectionManager::logMessage,
            this, &P2PChatWidget::appendLog);
    connect(m_manager, &ConnectionManager::textMessageReceived,
            this, &P2PChatWidget::onTextMessageReceived);
    connect(m_manager, &ConnectionManager::fileReceived,
            this, &P2PChatWidget::onFileReceived);
    connect(m_manager, &ConnectionManager::fileTransferProgress,
            this, &P2PChatWidget::onFileTransferProgress);
    connect(m_manager, &ConnectionManager::peerConnected,
            this, &P2PChatWidget::onPeerConnected);
    connect(m_manager, &ConnectionManager::peerDisconnected,
            this, &P2PChatWidget::onPeerDisconnected);
}

// ============================================================
// onSendText — 发送文本消息
// ============================================================
void P2PChatWidget::onSendText()
{
    QString ip = ui->lineEdit_IP->text().trimmed();
    QString text = ui->lineEdit_Text->text().trimmed();

    if (ip.isEmpty()) {
        appendLog("请输入目标 IP 地址");
        return;
    }
    if (text.isEmpty()) {
        appendLog("请输入要发送的消息");
        return;
    }

    m_manager->sendTo(ip, text);
    ui->lineEdit_Text->clear();
    ui->lineEdit_Text->setFocus();
}

// ============================================================
// onSelectFile — 选择要发送的文件
// ============================================================
void P2PChatWidget::onSelectFile()
{
    QString filePath = QFileDialog::getOpenFileName(this, "选择文件");
    if (!filePath.isEmpty()) {
        m_selectedFilePath = filePath;
        QFileInfo fi(filePath);
        ui->textEdit_Log->append(
            QString("已选择文件: %1 (%2 字节)").arg(fi.fileName()).arg(fi.size()));
    }
}

// ============================================================
// onSendFile — 向目标 IP 发送已选中的文件
// ============================================================
void P2PChatWidget::onSendFile()
{
    QString ip = ui->lineEdit_IP->text().trimmed();
    if (ip.isEmpty()) {
        appendLog("请输入目标 IP 地址");
        return;
    }
    if (m_selectedFilePath.isEmpty()) {
        appendLog("请先选择要发送的文件");
        return;
    }

    m_manager->sendFileTo(ip, m_selectedFilePath);
}

// ============================================================
// appendLog — 带时间戳的日志追加
// ============================================================
void P2PChatWidget::appendLog(const QString &msg)
{
    QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    ui->textEdit_Log->append(QString("[%1] %2").arg(time, msg));
}

// ============================================================
// onTextMessageReceived — 收到文本消息，显示到日志区
// ============================================================
void P2PChatWidget::onTextMessageReceived(const QString &peerInfo, const QString &text)
{
    QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    ui->textEdit_Log->append(
        QString("[%1] %2: %3").arg(time, peerInfo, text));
}

// ============================================================
// onFileReceived — 收到文件，显示文件名和保存路径
// ============================================================
void P2PChatWidget::onFileReceived(const QString &peerInfo, const QString &fileName, const QString &savePath)
{
    QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    ui->textEdit_Log->append(
        QString("[%1] 收到来自 %2 的文件: %3").arg(time, peerInfo, fileName));
    QFileInfo fi(savePath);
    qint64 size = fi.size();
    QString sizeStr;
    if (size < 1024)
        sizeStr = QString("%1 B").arg(size);
    else if (size < 1024 * 1024)
        sizeStr = QString("%1 KB").arg(size / 1024.0, 0, 'f', 1);
    else
        sizeStr = QString("%1 MB").arg(size / (1024.0 * 1024.0), 0, 'f', 2);
    ui->textEdit_Log->append(
        QString("  保存至: %1 (%2)").arg(savePath, sizeStr));
}

// ============================================================
// onFileTransferProgress — 文件传输进度，窗口标题显示百分比
// ============================================================
void P2PChatWidget::onFileTransferProgress(const QString &fileName, qint64 bytesReceived, qint64 totalBytes)
{
    int percent = (totalBytes > 0) ? static_cast<int>(bytesReceived * 100 / totalBytes) : 0;
    if (percent / 10 != m_lastFileProgress / 10 || bytesReceived == totalBytes) {
        m_lastFileProgress = percent;
        if (totalBytes > 0) {
            setWindowTitle(QString("正在接收 %1: %2%").arg(fileName).arg(percent));
        }
    }
    if (bytesReceived == totalBytes) {
        setWindowTitle("P2P TCP Chat");
        m_lastFileProgress = -1;
    }
}

// ============================================================
// onPeerConnected — 有节点连入
// ============================================================
void P2PChatWidget::onPeerConnected(const QString &peerInfo)
{
    QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    ui->textEdit_Log->append(
        QString("[%1] 已连接: %2").arg(time, peerInfo));
}

// ============================================================
// onPeerDisconnected — 有节点断开
// ============================================================
void P2PChatWidget::onPeerDisconnected(const QString &peerInfo)
{
    QString time = QDateTime::currentDateTime().toString("HH:mm:ss");
    ui->textEdit_Log->append(
        QString("[%1] 已断开: %2").arg(time, peerInfo));
}
