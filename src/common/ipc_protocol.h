#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace g9::ipc
{

constexpr int ProtocolVersion = 1;
constexpr int MaximumFrameBytes = 4096;

enum class Module
{
    ProcessEngine,
    ThreadPoolEngine,
    BatchPipeline,
    Coordinator
};

enum class MessageType
{
    JobSubmitted,
    JobProgress,
    JobResult,
    BatchSubmitted,
    BatchProgress,
    BatchCompleted,
    PerformanceSummary,
    ModuleError
};

enum class ImageOperation
{
    Grayscale,
    Brightness,
    Blur
};

struct JobDescriptor
{
    QString jobId;
    QString inputPath;
    QString outputPath;
    ImageOperation operation = ImageOperation::Grayscale;
    int parameter = 0;
    quint64 submittedOrder = 0;
};

struct ImageMetadata
{
    QString path;
    int width = 0;
    int height = 0;
    QString format;
    qint64 fileSizeBytes = 0;
};

struct IpcMessage
{
    int version = ProtocolVersion;
    MessageType type = MessageType::JobSubmitted;
    Module sender = Module::Coordinator;
    Module recipient = Module::ProcessEngine;
    QString correlationId;
    QJsonObject payload;
};

struct DecodeResult
{
    IpcMessage message;
    QString error;

    bool ok() const;
};

QString moduleName(Module module);
QString messageTypeName(MessageType type);
QString operationName(ImageOperation operation);

bool validateJobDescriptor(const JobDescriptor &job, QString *error = nullptr);
QJsonObject jobDescriptorToJson(const JobDescriptor &job);
bool jobDescriptorFromJson(const QJsonObject &object,
                           JobDescriptor *job,
                           QString *error = nullptr);

bool validateImageMetadata(const ImageMetadata &image, QString *error = nullptr);
QJsonObject imageMetadataToJson(const ImageMetadata &image);
bool imageMetadataFromJson(const QJsonObject &object,
                           ImageMetadata *image,
                           QString *error = nullptr);

bool validateMessage(const IpcMessage &message, QString *error = nullptr);
QByteArray encodeMessage(const IpcMessage &message, QString *error = nullptr);
DecodeResult decodeMessage(const QByteArray &frame);

} // namespace g9::ipc
