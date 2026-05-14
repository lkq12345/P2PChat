#include "ConnectionManager.h"

// ============================================================
// 构造：初始化服务器但不启动监听（需调 startServer）
// ============================================================
ConnectionManager::ConnectionManager(quint16 port, QObject *parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
    , m_port(port)
{
    initConnect();
}

ConnectionManager::~ConnectionManager()
{
    for (Peer *peer : m_peers) {
        peer->deleteLater();
    }
    m_peers.clear();
}

// ============================================================
// initConnect — 统一管理所有固定信号连接
// ============================================================
void ConnectionManager::initConnect()
{
    // 有新的入站连接 → 创建 Peer
    connect(m_server, &QTcpServer::newConnection,
            this, &ConnectionManager::onNewConnection);
}

// ============================================================
// startServer — 开始监听端口
// ============================================================
bool ConnectionManager::startServer()
{
    if (!m_server->listen(QHostAddress::AnyIPv4, m_port)) {
        emit logMessage(QString("监听端口 %1 失败: %2")
                        .arg(m_port)
                        .arg(m_server->errorString()));
        return false;
    }

    emit logMessage(QString("正在监听端口 %1，本机IP: %2")
                    .arg(m_port)
                    .arg(localIP()));
    return true;
}

// ============================================================
// localIP — 获取本机局域网 IPv4 地址
// ============================================================
QString ConnectionManager::localIP() const
{
    const QList<QHostAddress> addresses = QNetworkInterface::allAddresses();
    for (const QHostAddress &addr : addresses) {
        if (addr != QHostAddress::LocalHost && addr != QHostAddress::LocalHostIPv6
            && addr.protocol() == QAbstractSocket::IPv4Protocol) {
            return addr.toString();
        }
    }
    return "127.0.0.1";
}

// ============================================================
// sendTo — 向指定 IP 发送文本消息
// 若已连接则直接发送，否则先建连再发
// ============================================================
void ConnectionManager::sendTo(const QString &ip, const QString &text)
{
    Peer *peer = findPeerByIP(ip);
    if (peer) {
        // 已有连接，直接发送
        peer->sendText(text);
        emit logMessage(QString("[我 -> %1] %2").arg(ip).arg(text));
    } else {
        // 未连接 — 先建连，连接成功后发送
        emit logMessage(QString("正在连接 %1...").arg(ip));

        // 发给自己时走回环地址，使单机可自测
        QString targetIp = (ip == localIP()) ? "127.0.0.1" : ip;

        QTcpSocket *socket = new QTcpSocket(this);

        // 记录待发送信息
        PendingOutbound info;
        info.ip = ip;
        info.text = text;
        info.isFile = false;
        m_pendingOutbound.insert(socket, info);

        connect(socket, &QTcpSocket::connected,
                this, &ConnectionManager::onOutboundConnected);
        connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, &ConnectionManager::onOutboundError);

        socket->connectToHost(targetIp, m_port);
    }
}

// ============================================================
// sendFileTo — 向指定 IP 发送文件
// 若已连接则直接发送，否则先建连再发
// ============================================================
void ConnectionManager::sendFileTo(const QString &ip, const QString &filePath)
{
    Peer *peer = findPeerByIP(ip);
    if (peer) {
        peer->sendFile(filePath);
        emit logMessage(QString("正在向 %1 发送文件...").arg(ip));
    } else {
        emit logMessage(QString("正在连接 %1 以发送文件...").arg(ip));

        // 发给自己时走回环地址，使单机可自测
        QString targetIp = (ip == localIP()) ? "127.0.0.1" : ip;

        QTcpSocket *socket = new QTcpSocket(this);

        // 记录待发送信息
        PendingOutbound info;
        info.ip = ip;
        info.filePath = filePath;
        info.isFile = true;
        m_pendingOutbound.insert(socket, info);

        connect(socket, &QTcpSocket::connected,
                this, &ConnectionManager::onOutboundConnected);
        connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, &ConnectionManager::onOutboundError);

        socket->connectToHost(targetIp, m_port);
    }
}

// ============================================================
// isConnectedTo — 是否已连接到指定 IP
// ============================================================
bool ConnectionManager::isConnectedTo(const QString &ip) const
{
    return findPeerByIP(ip) != nullptr;
}

// ============================================================
// onNewConnection — QTcpServer 收到新连接
// 去重后创建 Peer 对象
// ============================================================
void ConnectionManager::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        QString ip = socket->peerAddress().toString();

        // 已存在该 IP 的连接则拒绝
        if (findPeerByIP(ip)) {
            emit logMessage(QString("来自 %1 的重复连接，已拒绝").arg(ip));
            socket->deleteLater();
            continue;
        }

        Peer *peer = createPeer(socket);
        emit logMessage(QString("收到来自 %1 的连接").arg(peer->peerInfo()));
    }
}

// ============================================================
// onOutboundConnected — 出站连接建立成功
// 查询 PendingOutbound 信息，发送文本或文件
// ============================================================
void ConnectionManager::onOutboundConnected()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket || !m_pendingOutbound.contains(socket))
        return;

    PendingOutbound info = m_pendingOutbound.take(socket);
    Peer *peer = createPeer(socket);

    if (info.isFile) {
        peer->sendFile(info.filePath);
        emit logMessage(QString("正在向 %1 发送文件...").arg(info.ip));
    } else {
        peer->sendText(info.text);
        emit logMessage(QString("[我 -> %1] %2").arg(info.ip, info.text));
    }
}

// ============================================================
// onOutboundError — 出站连接失败
// ============================================================
void ConnectionManager::onOutboundError(QAbstractSocket::SocketError)
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket)
        return;

    m_pendingOutbound.remove(socket);
    emit logMessage(QString("连接失败: %1").arg(socket->errorString()));
    socket->deleteLater();
}

// ============================================================
// onPeerDisconnected — 对端断开，从列表中移除
// ============================================================
void ConnectionManager::onPeerDisconnected(const QString &peerInfo)
{
    for (int i = 0; i < m_peers.size(); ++i) {
        if (m_peers[i]->peerInfo() == peerInfo) {
            emit logMessage(QString("已断开: %1").arg(peerInfo));
            m_peers[i]->deleteLater();
            m_peers.removeAt(i);
            break;
        }
    }
    emit peerDisconnected(peerInfo);
}

// ============================================================
// findPeerByIP — 按 IP 查找已连接的 Peer
// ============================================================
Peer* ConnectionManager::findPeerByIP(const QString &ip) const
{
    for (Peer *peer : m_peers) {
        if (peer->peerAddress().toString() == ip) {
            return peer;
        }
    }
    return nullptr;
}

// ============================================================
// createPeer — 包装 socket 为 Peer，注册信号并加入列表
// ============================================================
Peer* ConnectionManager::createPeer(QTcpSocket *socket)
{
    Peer *peer = new Peer(socket, this);

    // 透传 Peer 信号到 ConnectionManager（方便 UI 层统一连接）
    connect(peer, &Peer::textMessageReceived,
            this, &ConnectionManager::textMessageReceived);
    connect(peer, &Peer::fileReceived,
            this, &ConnectionManager::fileReceived);
    connect(peer, &Peer::fileTransferProgress,
            this, &ConnectionManager::fileTransferProgress);
    connect(peer, &Peer::disconnected,
            this, &ConnectionManager::onPeerDisconnected);

    m_peers.append(peer);
    emit peerConnected(peer->peerInfo());
    return peer;
}
