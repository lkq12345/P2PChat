#ifndef P2PCHATWIDGET_H
#define P2PCHATWIDGET_H

#include <QWidget>
#include <QDateTime>
#include "ConnectionManager.h"

QT_BEGIN_NAMESPACE
namespace Ui { class P2PChatWidget; }
QT_END_NAMESPACE

// ============================================================
// P2PChatWidget — 主界面
//   负责 UI 交互、信号连接、日志显示
// ============================================================
class P2PChatWidget : public QWidget
{
    Q_OBJECT

public:
    P2PChatWidget(QWidget *parent = nullptr);
    ~P2PChatWidget();

private slots:
    // UI 交互
    void onSendText();        // 点击"发送消息"
    void onSelectFile();      // 点击"选择文件"
    void onSendFile();        // 点击"发送文件"
    void appendLog(const QString &msg);   // 追加日志

    // ConnectionManager 信号处理
    void onTextMessageReceived(const QString &peerInfo, const QString &text);
    void onFileReceived(const QString &peerInfo, const QString &fileName, const QString &savePath);
    void onFileTransferProgress(const QString &fileName, qint64 bytesReceived, qint64 totalBytes);
    void onPeerConnected(const QString &peerInfo);
    void onPeerDisconnected(const QString &peerInfo);

private:
    void initConnect();       // 统一管理所有信号连接

    Ui::P2PChatWidget *ui;
    ConnectionManager *m_manager;           // 连接管理器
    QString m_selectedFilePath;             // 当前选中的待发送文件路径
    qint64 m_lastFileProgress = -1;         // 上次文件进度百分比
};

#endif // P2PCHATWIDGET_H