#ifndef PEER_H
#define PEER_H

#include <QObject>
#include <QTcpSocket>
#include <QFile>
#include <QHostAddress>
#include "Protocol.h"

// ============================================================
// Peer — 单个远程节点
// 包装一个已连接的 QTcpSocket，负责：
//   - 协议解析（状态机：等待头部 → 等待载荷）
//   - 文本/文件收发
//   - 文件接收状态管理（分块重组）
// ============================================================
class Peer : public QObject
{
    Q_OBJECT
public:
    explicit Peer(QTcpSocket *socket, QObject *parent = nullptr);
    ~Peer();

    // 获取对端信息
    QHostAddress peerAddress() const { return m_socket->peerAddress(); }
    quint16 peerPort() const { return m_socket->peerPort(); }
    QString peerInfo() const { return m_peerInfo; }
    bool isConnected() const { return m_socket->state() == QAbstractSocket::ConnectedState; }

    // 发送接口
    void sendText(const QString &text);       // 发送文本消息
    void sendFile(const QString &filePath);   // 发送文件（自动分块）

signals:
    // 收到文本消息
    void textMessageReceived(const QString &peerInfo, const QString &text);
    // 收到完整文件（保存到本地后触发）
    void fileReceived(const QString &peerInfo, const QString &fileName, const QString &savePath);
    // 文件传输进度
    void fileTransferProgress(const QString &fileName, qint64 bytesReceived, qint64 totalBytes);
    // 对端断开连接
    void disconnected(const QString &peerInfo);

private slots:
    void onReadyRead();       // socket 可读时回调
    void onDisconnected();    // socket 断开时回调

private:
    void initConnect();           // 统一管理信号连接
    void processPayload(const QByteArray &payload);  // 处理已完整收到的载荷

    QTcpSocket *m_socket;         // TCP socket

    // 对端标识 "IP:Port"
    QString m_peerInfo;

    // -------- 协议状态机 --------
    enum State { WaitingHeader, WaitingPayload };
    State m_state = WaitingHeader;         // 当前状态
    Protocol::MessageType m_currentType;   // 当前正在解析的消息类型
    quint32 m_payloadSize = 0;             // 当前消息的载荷长度
    QByteArray m_buffer;                   // 数据缓冲区（累计 socket 数据）

    // -------- 文件接收状态 --------
    QFile   *m_recvFile     = nullptr;     // 正在写入的本地文件
    QString  m_recvFileName;               // 原始文件名
    qint64   m_recvFileSize = 0;           // 文件总大小
    qint64   m_recvFileBytes = 0;          // 已接收字节数
    QString  m_recvSavePath;               // 本地保存路径
};

#endif // PEER_H
