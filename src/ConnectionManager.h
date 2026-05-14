#ifndef CONNECTIONMANAGER_H
#define CONNECTIONMANAGER_H

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QList>
#include <QMap>
#include <QNetworkInterface>
#include "Peer.h"

// ============================================================
// ConnectionManager — 连接管理器
//   - 运行 QTcpServer 监听入站连接
//   - 管理所有已连接的 Peer 对象
//   - 提供 sendTo / sendFileTo 按 IP 发送（自动建连）
// ============================================================
class ConnectionManager : public QObject
{
    Q_OBJECT
public:
    explicit ConnectionManager(quint16 port = 12345, QObject *parent = nullptr);
    ~ConnectionManager();

    bool startServer();                     // 启动 TCP 服务端监听
    QString localIP() const;                // 获取本机局域网 IP
    quint16 serverPort() const { return m_port; }

    // 向指定 IP 发送消息/文件（若未连接则先建连）
    void sendTo(const QString &ip, const QString &text);
    void sendFileTo(const QString &ip, const QString &filePath);

    bool isConnectedTo(const QString &ip) const;

signals:
    // 以下信号直接透传自 Peer
    void textMessageReceived(const QString &peerInfo, const QString &text);
    void fileReceived(const QString &peerInfo, const QString &fileName, const QString &savePath);
    void fileTransferProgress(const QString &fileName, qint64 bytesReceived, qint64 totalBytes);
    void peerConnected(const QString &peerInfo);
    void peerDisconnected(const QString &peerInfo);
    void logMessage(const QString &msg);

private slots:
    void onNewConnection();                     // 有新入站连接
    void onPeerDisconnected(const QString &peerInfo);  // 有对端断开
    void onOutboundConnected();                 // 出站连接成功
    void onOutboundError(QAbstractSocket::SocketError);  // 出站连接失败

private:
    // 待建立的出站连接信息
    struct PendingOutbound {
        QString ip;
        QString text;       // 待发送文本（仅文本消息）
        QString filePath;   // 待发送文件路径（仅文件传输）
        bool isFile = false;
    };

    void initConnect();                  // 统一管理信号连接
    Peer* findPeerByIP(const QString &ip) const;   // 按 IP 查找已连接的 Peer
    Peer* createPeer(QTcpSocket *socket);          // 创建并注册 Peer

    QTcpServer *m_server;                // TCP 服务端（监听端口）
    quint16 m_port;                      // 监听端口号
    QList<Peer*> m_peers;                // 已连接的 Peer 列表
    QMap<QTcpSocket*, PendingOutbound> m_pendingOutbound;  // 正在连接的出站请求
};

#endif // CONNECTIONMANAGER_H