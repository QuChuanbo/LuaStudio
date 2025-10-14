#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <QByteArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QFile>

// 协议魔术字
const quint32 PROTOCOL_MAGIC = 0x4C554144; // "LUAD"

// 协议版本
const quint32 PROTOCOL_VERSION = 0x00010000; // 1.0.0

// 指令ID定义
enum CommandID {
    CMD_FILE_COMPARE = 1,    // 文件对比
    CMD_DEBUG_START = 2,     // 调试发起
    CMD_SCRIPT_DOWNLOAD = 3, // 脚本下载
    CMD_SCRIPT_UPLOAD = 4    // 脚本上传
};

// 对比结果标志
enum CompareResult {
    COMPARE_NOT_EXIST = 0,   // 不存在
    COMPARE_MATCH = 1,       // 一致
    COMPARE_MISMATCH = 2     // 不一致
};

// 连接/下载结果
enum OperationResult {
    RESULT_FAILURE = 0,      // 失败
    RESULT_SUCCESS = 1       // 成功
};

// 消息头结构（固定20字节）
#pragma pack(push, 1)
struct MessageHeader {
    quint32 magic;           // 魔术字 0x4C554144
    quint32 totalLength;     // 消息总长度（头+体）
    quint32 cmdId;           // 指令ID
    quint32 cmdCount;        // 指令计数
    quint32 reserved;        // 保留字段
};
#pragma pack(pop)

// 协议工具类
class ProtocolHelper {
public:
    // 计算文件MD5
    static QString calculateMD5(const QString &content) {
        QCryptographicHash hash(QCryptographicHash::Md5);
        hash.addData(content.toUtf8());
        return QString(hash.result().toHex());
    }
    
    // 计算文件MD5（从文件）
    static QString calculateFileMD5(const QString &filePath) {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly)) {
            return QString();
        }
        
        QCryptographicHash hash(QCryptographicHash::Md5);
        if (hash.addData(&file)) {
            return QString(hash.result().toHex());
        }
        return QString();
    }
    
    // 打包消息
    static QByteArray packMessage(quint32 cmdId, quint32 cmdCount, const QJsonObject &body) {
        QJsonDocument doc(body);
        QByteArray bodyData = doc.toJson(QJsonDocument::Compact);
        
        MessageHeader header;
        header.magic = PROTOCOL_MAGIC;
        header.totalLength = sizeof(MessageHeader) + bodyData.size();
        header.cmdId = cmdId;
        header.cmdCount = cmdCount;
        header.reserved = 0;
        
        QByteArray message;
        message.append(reinterpret_cast<const char*>(&header), sizeof(MessageHeader));
        message.append(bodyData);
        
        return message;
    }
    
    // 解包消息
    static bool unpackMessage(const QByteArray &data, MessageHeader &header, QJsonObject &body) {
        if (data.size() < static_cast<int>(sizeof(MessageHeader))) {
            return false;
        }
        
        // 解析消息头
        memcpy(&header, data.constData(), sizeof(MessageHeader));
        
        // 验证魔术字
        if (header.magic != PROTOCOL_MAGIC) {
            return false;
        }
        
        // 验证长度
        if (data.size() < static_cast<int>(header.totalLength)) {
            return false;
        }
        
        // 解析消息体
        QByteArray bodyData = data.mid(sizeof(MessageHeader), 
                                       header.totalLength - sizeof(MessageHeader));
        QJsonDocument doc = QJsonDocument::fromJson(bodyData);
        if (doc.isNull() || !doc.isObject()) {
            return false;
        }
        
        body = doc.object();
        return true;
    }
    
    // 创建文件对比指令
    static QByteArray createFileCompareCommand(quint32 cmdCount, 
                                               const QString &scriptName, 
                                               const QString &md5) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["md5"] = md5;
        return packMessage(CMD_FILE_COMPARE, cmdCount, body);
    }
    
    // 创建文件对比响应
    static QByteArray createFileCompareResponse(quint32 cmdCount, 
                                                const QString &scriptName,
                                                int compareResult) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["compareResult"] = compareResult;
        return packMessage(CMD_FILE_COMPARE, cmdCount, body);
    }
    
    // 创建调试发起指令
    static QByteArray createDebugStartCommand(quint32 cmdCount,
                                              const QString &scriptName,
                                              int debugPort) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["debugPort"] = debugPort;
        return packMessage(CMD_DEBUG_START, cmdCount, body);
    }
    
    // 创建调试发起响应
    static QByteArray createDebugStartResponse(quint32 cmdCount,
                                               const QString &scriptName,
                                               int connectResult) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["connectResult"] = connectResult;
        return packMessage(CMD_DEBUG_START, cmdCount, body);
    }
    
    // 创建脚本下载指令
    static QByteArray createScriptDownloadCommand(quint32 cmdCount,
                                                  const QString &scriptName,
                                                  const QString &scriptContent,
                                                  const QString &md5) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["scriptContent"] = scriptContent;
        body["md5"] = md5;
        return packMessage(CMD_SCRIPT_DOWNLOAD, cmdCount, body);
    }
    
    // 创建脚本下载响应
    static QByteArray createScriptDownloadResponse(quint32 cmdCount,
                                                   const QString &scriptName,
                                                   int downloadResult) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["downloadResult"] = downloadResult;
        return packMessage(CMD_SCRIPT_DOWNLOAD, cmdCount, body);
    }
    
    // 创建脚本上传指令
    static QByteArray createScriptUploadCommand(quint32 cmdCount,
                                                const QString &scriptName) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        return packMessage(CMD_SCRIPT_UPLOAD, cmdCount, body);
    }
    
    // 创建脚本上传响应
    static QByteArray createScriptUploadResponse(quint32 cmdCount,
                                                 const QString &scriptName,
                                                 const QString &scriptContent,
                                                 const QString &md5) {
        QJsonObject body;
        body["scriptName"] = scriptName;
        body["scriptContent"] = scriptContent;
        body["md5"] = md5;
        return packMessage(CMD_SCRIPT_UPLOAD, cmdCount, body);
    }
};

#endif // PROTOCOL_H
