#include "Peer.h"
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QDataStream>

// ============================================================
// 构造：接管 socket，记录对端信息，初始化信号连接
// ============================================================
Peer::Peer(QTcpSocket *socket, QObject *parent)
    : QObject(parent)
    , m_socket(socket)
{
    m_socket->setParent(this);
    m_peerInfo = QString("%1:%2").arg(m_socket->peerAddress().toString())
                                 .arg(m_socket->peerPort());

    initConnect();
}

Peer::~Peer()
{
    // 清理未完成的文件接收
    if (m_recvFile) {
        m_recvFile->close();
        delete m_recvFile;
    }
    m_socket->abort();
}

// ============================================================
// initConnect — 统一管理所有信号连接
// ============================================================
void Peer::initConnect()
{
    // socket 数据到达 → 协议解析
    connect(m_socket, &QTcpSocket::readyRead, this, &Peer::onReadyRead);
    // socket 断开 → 清理并通知上层
    connect(m_socket, &QTcpSocket::disconnected, this, &Peer::onDisconnected);
}

// ============================================================
// 发送文本消息
// ============================================================
void Peer::sendText(const QString &text)
{
    QByteArray data = Protocol::makeTextMessage(text);
    m_socket->write(data);
    m_socket->flush();
}

// ============================================================
// 发送文件（分块发送，每块 64KB）
// 1. 先发 FileInfo（文件名 + 总大小）
// 2. 循环发 FileData 直到文件读完
// ============================================================
void Peer::sendFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }

    QFileInfo fi(filePath);
    QString fileName = fi.fileName();
    qint64 fileSize = file.size();

    // 发送文件信息头
    QByteArray infoData = Protocol::makeFileInfo(fileName, fileSize);
    m_socket->write(infoData);

    // 分块发送文件数据
    char buf[Protocol::FILE_CHUNK_SIZE];
    qint64 bytesRead;
    while ((bytesRead = file.read(buf, Protocol::FILE_CHUNK_SIZE)) > 0) {
        QByteArray chunkData = Protocol::makeFileData(QByteArray(buf, bytesRead));
        m_socket->write(chunkData);
    }
    m_socket->flush();
    file.close();
}

// ============================================================
// onReadyRead — QTcpSocket 数据到达
// 环形缓冲区自动拼接 TCP 流，状态机驱动解析：
//   WaitingHeader → 收满 4 字节 → WaitingPayload
//   WaitingPayload → 收满 payloadSize 字节 → processPayload
// ============================================================
void Peer::onReadyRead()
{
    m_buffer.append(m_socket->readAll());

    while (true) {
        // ---- 状态一：等待完整头部 ----
        if (m_state == WaitingHeader) {
            if (m_buffer.size() < Protocol::HEADER_SIZE)
                break;

            // 解析 4 字节头部：[类型(1)][载荷长度_高字节][中字节][低字节]
            quint8 type = static_cast<quint8>(m_buffer[0]);
            m_currentType = static_cast<Protocol::MessageType>(type);
            m_payloadSize = (static_cast<quint32>(static_cast<quint8>(m_buffer[1])) << 16)
                          | (static_cast<quint32>(static_cast<quint8>(m_buffer[2])) << 8)
                          | static_cast<quint32>(static_cast<quint8>(m_buffer[3]));

            m_buffer.remove(0, Protocol::HEADER_SIZE);
            m_state = WaitingPayload;
        }

        // ---- 状态二：等待完整载荷 ----
        if (m_state == WaitingPayload) {
            if (m_buffer.size() < static_cast<int>(m_payloadSize))
                break;

            QByteArray payload = m_buffer.left(m_payloadSize);
            m_buffer.remove(0, m_payloadSize);
            processPayload(payload);
            m_state = WaitingHeader;
        }
    }
}

// ============================================================
// onDisconnected — 对端断开，清理文件接收状态
// ============================================================
void Peer::onDisconnected()
{
    // 正在接收文件则删除不完整的文件
    if (m_recvFile) {
        m_recvFile->close();
        m_recvFile->remove();
        delete m_recvFile;
        m_recvFile = nullptr;
    }
    emit disconnected(m_peerInfo);
}

// ============================================================
// processPayload — 根据消息类型处理完整载荷
// ============================================================
void Peer::processPayload(const QByteArray &payload)
{
    switch (m_currentType) {

    // ---- 文本消息 ----
    case Protocol::Text: {
        QString text = QString::fromUtf8(payload);
        emit textMessageReceived(m_peerInfo, text);
        break;
    }

    // ---- 文件信息 —— 初始化接收状态 ----
    case Protocol::FileInfo: {
        // 如果正在接收上一个文件，丢弃
        if (m_recvFile) {
            m_recvFile->close();
            m_recvFile->remove();
            delete m_recvFile;
            m_recvFile = nullptr;
        }

        // 解析 FileInfo 载荷：[文件名长度(2B)] [文件名] [文件大小(8B)]
        QDataStream stream(payload);
        stream.setByteOrder(QDataStream::BigEndian);

        quint16 nameLen;
        stream >> nameLen;

        QByteArray nameBytes(nameLen, '\0');
        stream.readRawData(nameBytes.data(), nameLen);
        m_recvFileName = QString::fromUtf8(nameBytes);

        stream >> m_recvFileSize;
        m_recvFileBytes = 0;

        // 创建接收目录 ./received/
        QString downloadDir = QDir::currentPath() + "/received";
        QDir().mkpath(downloadDir);

        // 文件名冲突时自动添加编号后缀
        m_recvSavePath = downloadDir + "/" + m_recvFileName;
        if (QFile::exists(m_recvSavePath)) {
            int dot = m_recvFileName.lastIndexOf('.');
            QString base = (dot > 0) ? m_recvFileName.left(dot) : m_recvFileName;
            QString ext = (dot > 0) ? m_recvFileName.mid(dot) : "";
            for (int i = 1; i < 999; ++i) {
                QString candidate = downloadDir + "/" + base + "_(" + QString::number(i) + ")" + ext;
                if (!QFile::exists(candidate)) {
                    m_recvSavePath = candidate;
                    break;
                }
            }
        }

        // 创建文件用于写入
        m_recvFile = new QFile(m_recvSavePath);
        if (!m_recvFile->open(QIODevice::WriteOnly)) {
            delete m_recvFile;
            m_recvFile = nullptr;
            return;
        }

        // 空文件直接完成
        if (m_recvFileSize == 0) {
            m_recvFile->close();
            delete m_recvFile;
            m_recvFile = nullptr;
            emit fileReceived(m_peerInfo, m_recvFileName, m_recvSavePath);
        }
        break;
    }

    // ---- 文件数据块 —— 追加写入并检查是否完成 ----
    case Protocol::FileData: {
        if (!m_recvFile) {
            // 没有 FileInfo 就收到 FileData，忽略
            break;
        }

        m_recvFile->write(payload);
        m_recvFileBytes += payload.size();
        emit fileTransferProgress(m_recvFileName, m_recvFileBytes, m_recvFileSize);

        // 收满文件大小 → 完成
        if (m_recvFileBytes >= m_recvFileSize) {
            m_recvFile->close();
            delete m_recvFile;
            m_recvFile = nullptr;
            emit fileReceived(m_peerInfo, m_recvFileName, m_recvSavePath);
        }
        break;
    }
    }
}
