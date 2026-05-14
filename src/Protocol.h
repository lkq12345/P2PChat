#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QtGlobal>
#include <QByteArray>
#include <QDataStream>
#include <QString>

// ============================================================
// 协议定义：自定义 TCP 应用层协议
// 报文格式: [1字节消息类型][3字节载荷长度(大端)][载荷数据]
// ============================================================
namespace Protocol {
    // 消息类型枚举
    enum MessageType : quint8 {
        Text     = 0x01,   // 文本消息
        FileInfo = 0x02,   // 文件信息（文件名+大小）
        FileData = 0x03    // 文件二进制数据块
    };

    // 协议常量
    const int HEADER_SIZE      = 4;        // 头部固定 4 字节
    const int FILE_CHUNK_SIZE  = 65536;    // 文件分块大小 64KB

    // 构造协议头部
    inline QByteArray makeHeader(MessageType type, quint32 payloadSize) {
        QByteArray header(HEADER_SIZE, '\0');
        header[0] = static_cast<char>(type);
        header[1] = static_cast<char>((payloadSize >> 16) & 0xFF);
        header[2] = static_cast<char>((payloadSize >> 8) & 0xFF);
        header[3] = static_cast<char>(payloadSize & 0xFF);
        return header;
    }

    // 构造文本消息（header + UTF-8 编码文本）
    inline QByteArray makeTextMessage(const QString &text) {
        QByteArray payload = text.toUtf8();
        return makeHeader(Text, payload.size()) + payload;
    }

    // 构造文件信息消息（header + 文件名长度(2B) + 文件名 + 文件大小(8B)）
    inline QByteArray makeFileInfo(const QString &fileName, qint64 fileSize) {
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream.setByteOrder(QDataStream::BigEndian);

        QByteArray nameBytes = fileName.toUtf8();
        stream << quint16(nameBytes.size());
        stream.writeRawData(nameBytes.constData(), nameBytes.size());
        stream << fileSize;

        return makeHeader(FileInfo, payload.size()) + payload;
    }

    // 构造文件数据块消息（header + 原始二进制数据）
    inline QByteArray makeFileData(const QByteArray &data) {
        return makeHeader(FileData, data.size()) + data;
    }
}

#endif // PROTOCOL_H
