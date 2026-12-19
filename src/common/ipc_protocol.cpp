#include "ipc_protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

#include <cmath>
#include <limits>

namespace g9::ipc
{
namespace
{

constexpr int MaximumIdBytes = 128;
constexpr int MaximumPathBytes = 1024;
constexpr int MaximumFormatBytes = 16;
constexpr qint64 MaximumSafeJsonInteger = 9007199254740991LL;

bool fail(QString *error, const QString &message)
{
    if (error != nullptr)
    {
        *error = message;
    }
    return false;
}

bool validText(const QString &text, int maxBytes)
{
    return !text.trimmed().isEmpty()
        && text.toUtf8().size() <= maxBytes;
}

bool readString(const QJsonObject &object,
                const QString &key,
                int maxBytes,
                QString *value,
                QString *error)
{
    const QJsonValue jsonValue = object.value(key);
    if (!jsonValue.isString())
    {
        return fail(error, QStringLiteral("Field '%1' must be a string.").arg(key));
    }

    const QString text = jsonValue.toString();
    if (!validText(text, maxBytes))
    {
        return fail(error, QStringLiteral("Field '%1' is empty or too long.").arg(key));
    }

    *value = text;
    return true;
}

bool readInteger(const QJsonValue &value,
                 const QString &field,
                 qint64 minimum,
                 qint64 maximum,
                 qint64 *result,
                 QString *error)
{
    if (!value.isDouble())
    {
        return fail(error, QStringLiteral("Field '%1' must be an integer.").arg(field));
    }

    const double number = value.toDouble();
    if (!std::isfinite(number)
        || std::floor(number) != number
        || number < static_cast<double>(minimum)
        || number > static_cast<double>(maximum))
    {
        return fail(error, QStringLiteral("Field '%1' is outside its valid range.").arg(field));
    }

    *result = static_cast<qint64>(number);
    return true;
}

bool parseModule(const QString &name, Module *module)
{
    if (name == QStringLiteral("process"))
        *module = Module::ProcessEngine;
    else if (name == QStringLiteral("thread_pool"))
        *module = Module::ThreadPoolEngine;
    else if (name == QStringLiteral("batch"))
        *module = Module::BatchPipeline;
    else if (name == QStringLiteral("coordinator"))
        *module = Module::Coordinator;
    else
        return false;

    return true;
}

bool parseMessageType(const QString &name, MessageType *type)
{
    if (name == QStringLiteral("job.submit"))
        *type = MessageType::JobSubmitted;
    else if (name == QStringLiteral("job.progress"))
        *type = MessageType::JobProgress;
    else if (name == QStringLiteral("job.result"))
        *type = MessageType::JobResult;
    else if (name == QStringLiteral("batch.submit"))
        *type = MessageType::BatchSubmitted;
    else if (name == QStringLiteral("batch.progress"))
        *type = MessageType::BatchProgress;
    else if (name == QStringLiteral("batch.complete"))
        *type = MessageType::BatchCompleted;
    else if (name == QStringLiteral("performance.summary"))
        *type = MessageType::PerformanceSummary;
    else if (name == QStringLiteral("module.error"))
        *type = MessageType::ModuleError;
    else
        return false;

    return true;
}

bool parseOperation(const QString &name, ImageOperation *operation)
{
    if (name == QStringLiteral("grayscale"))
        *operation = ImageOperation::Grayscale;
    else if (name == QStringLiteral("brightness"))
        *operation = ImageOperation::Brightness;
    else if (name == QStringLiteral("blur"))
        *operation = ImageOperation::Blur;
    else
        return false;

    return true;
}

bool validProgress(const QJsonObject &payload, QString *error)
{
    qint64 progress = 0;
    return readInteger(payload.value(QStringLiteral("progress")),
                       QStringLiteral("progress"),
                       0,
                       100,
                       &progress,
                       error);
}

bool validateBatchJobs(const QJsonValue &value, QString *error)
{
    if (!value.isArray())
    {
        return fail(error, QStringLiteral("Field 'jobs' must be an array."));
    }

    const QJsonArray jobs = value.toArray();
    if (jobs.isEmpty())
    {
        return fail(error, QStringLiteral("A batch must contain at least one job."));
    }

    for (int index = 0; index < jobs.size(); ++index)
    {
        if (!jobs.at(index).isObject())
        {
            return fail(error, QStringLiteral("Each batch job must be an object."));
        }

        const QJsonObject entry = jobs.at(index).toObject();
        if (!entry.value(QStringLiteral("job")).isObject())
        {
            return fail(error, QStringLiteral("Each batch entry needs a job descriptor."));
        }

        JobDescriptor job;
        if (!jobDescriptorFromJson(entry.value(QStringLiteral("job")).toObject(),
                                   &job,
                                   error))
        {
            return false;
        }

        qint64 processingMs = 0;
        if (!readInteger(entry.value(QStringLiteral("processing_ms")),
                         QStringLiteral("processing_ms"),
                         0,
                         MaximumSafeJsonInteger,
                         &processingMs,
                         error))
        {
            return false;
        }
    }

    return true;
}

bool validatePerformancePoints(const QJsonValue &value, QString *error)
{
    if (!value.isArray())
    {
        return fail(error, QStringLiteral("Field 'points' must be an array."));
    }

    const QJsonArray points = value.toArray();
    if (points.isEmpty())
    {
        return fail(error, QStringLiteral("A performance summary needs at least one point."));
    }

    for (const QJsonValue &pointValue : points)
    {
        if (!pointValue.isObject())
        {
            return fail(error, QStringLiteral("Each performance point must be an object."));
        }

        const QJsonObject point = pointValue.toObject();
        const QJsonValue xValue = point.value(QStringLiteral("x"));
        const QJsonValue yValue = point.value(QStringLiteral("y"));

        if (!xValue.isDouble() || !yValue.isDouble()
            || !std::isfinite(xValue.toDouble())
            || !std::isfinite(yValue.toDouble())
            || xValue.toDouble() < 0.0
            || yValue.toDouble() < 0.0)
        {
            return fail(error, QStringLiteral("Performance point values must be finite and non-negative."));
        }
    }

    return true;
}

} // namespace

bool DecodeResult::ok() const
{
    return error.isEmpty();
}

QString moduleName(Module module)
{
    switch (module)
    {
    case Module::ProcessEngine: return QStringLiteral("process");
    case Module::ThreadPoolEngine: return QStringLiteral("thread_pool");
    case Module::BatchPipeline: return QStringLiteral("batch");
    case Module::Coordinator: return QStringLiteral("coordinator");
    }

    return {};
}

QString messageTypeName(MessageType type)
{
    switch (type)
    {
    case MessageType::JobSubmitted: return QStringLiteral("job.submit");
    case MessageType::JobProgress: return QStringLiteral("job.progress");
    case MessageType::JobResult: return QStringLiteral("job.result");
    case MessageType::BatchSubmitted: return QStringLiteral("batch.submit");
    case MessageType::BatchProgress: return QStringLiteral("batch.progress");
    case MessageType::BatchCompleted: return QStringLiteral("batch.complete");
    case MessageType::PerformanceSummary: return QStringLiteral("performance.summary");
    case MessageType::ModuleError: return QStringLiteral("module.error");
    }

    return {};
}

QString operationName(ImageOperation operation)
{
    switch (operation)
    {
    case ImageOperation::Grayscale: return QStringLiteral("grayscale");
    case ImageOperation::Brightness: return QStringLiteral("brightness");
    case ImageOperation::Blur: return QStringLiteral("blur");
    }

    return {};
}

bool validateJobDescriptor(const JobDescriptor &job, QString *error)
{
    if (!validText(job.jobId, MaximumIdBytes))
    {
        return fail(error, QStringLiteral("Job ID is empty or too long."));
    }

    if (!validText(job.inputPath, MaximumPathBytes)
        || !validText(job.outputPath, MaximumPathBytes))
    {
        return fail(error, QStringLiteral("Input and output paths must be non-empty and at most 1024 UTF-8 bytes."));
    }

    if (job.inputPath == job.outputPath)
    {
        return fail(error, QStringLiteral("Input and output paths must differ."));
    }

    switch (job.operation)
    {
    case ImageOperation::Grayscale:
        if (job.parameter != 0)
            return fail(error, QStringLiteral("Grayscale jobs require parameter 0."));
        break;
    case ImageOperation::Brightness:
        if (job.parameter < -255 || job.parameter > 255)
            return fail(error, QStringLiteral("Brightness parameter must be between -255 and 255."));
        break;
    case ImageOperation::Blur:
        if (job.parameter < 1 || job.parameter > 64)
            return fail(error, QStringLiteral("Blur radius must be between 1 and 64."));
        break;
    default:
        return fail(error, QStringLiteral("Unknown image operation."));
    }

    if (job.submittedOrder > static_cast<quint64>(MaximumSafeJsonInteger))
    {
        return fail(error, QStringLiteral("Submitted order is too large."));
    }

    if (error != nullptr)
        error->clear();
    return true;
}

QJsonObject jobDescriptorToJson(const JobDescriptor &job)
{
    return {
        {QStringLiteral("job_id"), job.jobId},
        {QStringLiteral("input_path"), job.inputPath},
        {QStringLiteral("output_path"), job.outputPath},
        {QStringLiteral("operation"), operationName(job.operation)},
        {QStringLiteral("parameter"), job.parameter},
        {QStringLiteral("submitted_order"), QString::number(job.submittedOrder)}
    };
}

bool jobDescriptorFromJson(const QJsonObject &object,
                           JobDescriptor *job,
                           QString *error)
{
    if (job == nullptr)
        return fail(error, QStringLiteral("Job output pointer is null."));

    JobDescriptor parsed;
    if (!readString(object, QStringLiteral("job_id"), MaximumIdBytes, &parsed.jobId, error)
        || !readString(object, QStringLiteral("input_path"), MaximumPathBytes, &parsed.inputPath, error)
        || !readString(object, QStringLiteral("output_path"), MaximumPathBytes, &parsed.outputPath, error))
    {
        return false;
    }

    QString operationText;
    if (!readString(object, QStringLiteral("operation"), 32, &operationText, error)
        || !parseOperation(operationText, &parsed.operation))
    {
        return fail(error, QStringLiteral("Unknown or invalid image operation."));
    }

    qint64 parameter = 0;
    if (!readInteger(object.value(QStringLiteral("parameter")),
                     QStringLiteral("parameter"),
                     -255,
                     255,
                     &parameter,
                     error))
    {
        return false;
    }
    parsed.parameter = static_cast<int>(parameter);

    const QJsonValue orderValue = object.value(QStringLiteral("submitted_order"));
    if (!orderValue.isString())
        return fail(error, QStringLiteral("Field 'submitted_order' must be a decimal string."));

    bool orderOk = false;
    parsed.submittedOrder = orderValue.toString().toULongLong(&orderOk);
    if (!orderOk)
        return fail(error, QStringLiteral("Field 'submitted_order' is invalid."));

    if (!validateJobDescriptor(parsed, error))
        return false;

    *job = parsed;
    return true;
}

bool validateImageMetadata(const ImageMetadata &image, QString *error)
{
    if (!validText(image.path, MaximumPathBytes))
        return fail(error, QStringLiteral("Image path is empty or too long."));
    if (image.width <= 0 || image.height <= 0)
        return fail(error, QStringLiteral("Image dimensions must be positive."));
    if (!validText(image.format, MaximumFormatBytes))
        return fail(error, QStringLiteral("Image format is empty or too long."));
    if (image.fileSizeBytes < 0
        || image.fileSizeBytes > MaximumSafeJsonInteger)
        return fail(error, QStringLiteral("Image file size is outside the supported range."));

    if (error != nullptr)
        error->clear();
    return true;
}

QJsonObject imageMetadataToJson(const ImageMetadata &image)
{
    return {
        {QStringLiteral("path"), image.path},
        {QStringLiteral("width"), image.width},
        {QStringLiteral("height"), image.height},
        {QStringLiteral("format"), image.format},
        {QStringLiteral("file_size_bytes"), QString::number(image.fileSizeBytes)}
    };
}

bool imageMetadataFromJson(const QJsonObject &object,
                           ImageMetadata *image,
                           QString *error)
{
    if (image == nullptr)
        return fail(error, QStringLiteral("Image metadata output pointer is null."));

    ImageMetadata parsed;
    if (!readString(object, QStringLiteral("path"), MaximumPathBytes, &parsed.path, error)
        || !readString(object, QStringLiteral("format"), MaximumFormatBytes, &parsed.format, error))
    {
        return false;
    }

    qint64 width = 0;
    qint64 height = 0;
    if (!readInteger(object.value(QStringLiteral("width")),
                     QStringLiteral("width"),
                     1,
                     std::numeric_limits<int>::max(),
                     &width,
                     error)
        || !readInteger(object.value(QStringLiteral("height")),
                        QStringLiteral("height"),
                        1,
                        std::numeric_limits<int>::max(),
                        &height,
                        error))
    {
        return false;
    }

    parsed.width = static_cast<int>(width);
    parsed.height = static_cast<int>(height);

    const QJsonValue sizeValue = object.value(QStringLiteral("file_size_bytes"));
    if (!sizeValue.isString())
        return fail(error, QStringLiteral("Field 'file_size_bytes' must be a decimal string."));

    bool sizeOk = false;
    parsed.fileSizeBytes = sizeValue.toString().toLongLong(&sizeOk);
    if (!sizeOk || !validateImageMetadata(parsed, error))
        return fail(error, QStringLiteral("Image file size is invalid."));

    *image = parsed;
    return true;
}

bool validateMessage(const IpcMessage &message, QString *error)
{
    if (message.version != ProtocolVersion)
        return fail(error, QStringLiteral("Unsupported protocol version."));
    if (moduleName(message.sender).isEmpty() || moduleName(message.recipient).isEmpty())
        return fail(error, QStringLiteral("Message sender or recipient is invalid."));
    if (messageTypeName(message.type).isEmpty())
        return fail(error, QStringLiteral("Message type is invalid."));
    if (!validText(message.correlationId, MaximumIdBytes))
        return fail(error, QStringLiteral("Correlation ID is empty or too long."));

    const QJsonObject &payload = message.payload;

    switch (message.type)
    {
    case MessageType::JobSubmitted:
    {
        if (!payload.value(QStringLiteral("job")).isObject())
            return fail(error, QStringLiteral("job.submit requires a job descriptor."));
        JobDescriptor job;
        if (!jobDescriptorFromJson(payload.value(QStringLiteral("job")).toObject(), &job, error))
            return false;
        if (job.jobId != message.correlationId)
            return fail(error, QStringLiteral("job.submit correlation ID must match the job ID."));
        break;
    }
    case MessageType::JobProgress:
    case MessageType::BatchProgress:
        if (!validProgress(payload, error))
            return false;
        break;

    case MessageType::JobResult:
    {
        const QJsonValue successValue = payload.value(QStringLiteral("success"));
        if (!successValue.isBool())
            return fail(error, QStringLiteral("job.result requires a boolean success field."));

        qint64 processingMs = 0;
        if (!readInteger(payload.value(QStringLiteral("processing_ms")),
                         QStringLiteral("processing_ms"),
                         0,
                         MaximumSafeJsonInteger,
                         &processingMs,
                         error))
            return false;

        if (successValue.toBool())
        {
            if (!payload.value(QStringLiteral("image")).isObject())
                return fail(error, QStringLiteral("A successful job.result requires image metadata."));
            ImageMetadata image;
            if (!imageMetadataFromJson(payload.value(QStringLiteral("image")).toObject(),
                                       &image,
                                       error))
                return false;
        }
        else
        {
            QString messageText;
            if (!readString(payload, QStringLiteral("error"), 1024, &messageText, error))
                return false;
        }
        break;
    }

    case MessageType::BatchSubmitted:
    {
        QString batchId;
        if (!readString(payload, QStringLiteral("batch_id"), MaximumIdBytes, &batchId, error))
            return false;
        if (batchId != message.correlationId)
            return fail(error, QStringLiteral("batch.submit correlation ID must match the batch ID."));
        if (!validateBatchJobs(payload.value(QStringLiteral("jobs")), error))
            return false;
        break;
    }

    case MessageType::BatchCompleted:
    {
        qint64 completed = 0;
        qint64 failed = 0;
        qint64 elapsed = 0;
        if (!readInteger(payload.value(QStringLiteral("completed_jobs")),
                         QStringLiteral("completed_jobs"), 0, MaximumSafeJsonInteger,
                         &completed, error)
            || !readInteger(payload.value(QStringLiteral("failed_jobs")),
                            QStringLiteral("failed_jobs"), 0, MaximumSafeJsonInteger,
                            &failed, error)
            || !readInteger(payload.value(QStringLiteral("elapsed_ms")),
                            QStringLiteral("elapsed_ms"), 0, MaximumSafeJsonInteger,
                            &elapsed, error))
            return false;
        break;
    }

    case MessageType::PerformanceSummary:
    {
        QString metric;
        QString unit;
        if (!readString(payload, QStringLiteral("metric"), 64, &metric, error)
            || !readString(payload, QStringLiteral("unit"), 32, &unit, error)
            || !validatePerformancePoints(payload.value(QStringLiteral("points")), error))
            return false;
        break;
    }

    case MessageType::ModuleError:
    {
        QString messageText;
        if (!readString(payload, QStringLiteral("error"), 1024, &messageText, error))
            return false;
        break;
    }
    }

    if (error != nullptr)
        error->clear();
    return true;
}

QByteArray encodeMessage(const IpcMessage &message, QString *error)
{
    if (!validateMessage(message, error))
        return {};

    const QJsonObject envelope{
        {QStringLiteral("version"), message.version},
        {QStringLiteral("type"), messageTypeName(message.type)},
        {QStringLiteral("sender"), moduleName(message.sender)},
        {QStringLiteral("recipient"), moduleName(message.recipient)},
        {QStringLiteral("correlation_id"), message.correlationId},
        {QStringLiteral("payload"), message.payload}
    };

    QByteArray frame = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
    if (frame.size() + 1 > MaximumFrameBytes)
    {
        fail(error, QStringLiteral("Encoded message exceeds the 4096-byte frame limit."));
        return {};
    }

    frame.append('\n');
    if (error != nullptr)
        error->clear();
    return frame;
}

DecodeResult decodeMessage(const QByteArray &frame)
{
    DecodeResult result;

    if (frame.isEmpty() || frame.size() > MaximumFrameBytes)
    {
        result.error = QStringLiteral("Frame is empty or exceeds the 4096-byte limit.");
        return result;
    }

    QByteArray json = frame;
    if (json.endsWith('\n'))
    {
        json.chop(1);
        if (json.endsWith('\r'))
            json.chop(1);
    }

    if (json.contains('\n') || json.contains('\r'))
    {
        result.error = QStringLiteral("A frame must contain exactly one JSON message.");
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        result.error = QStringLiteral("Invalid JSON frame: %1").arg(parseError.errorString());
        return result;
    }

    const QJsonObject object = document.object();
    qint64 version = 0;
    if (!readInteger(object.value(QStringLiteral("version")),
                     QStringLiteral("version"),
                     1,
                     std::numeric_limits<int>::max(),
                     &version,
                     &result.error))
        return result;

    IpcMessage message;
    message.version = static_cast<int>(version);

    QString typeText;
    QString senderText;
    QString recipientText;

    if (!readString(object, QStringLiteral("type"), 64, &typeText, &result.error)
        || !readString(object, QStringLiteral("sender"), 32, &senderText, &result.error)
        || !readString(object, QStringLiteral("recipient"), 32, &recipientText, &result.error)
        || !readString(object, QStringLiteral("correlation_id"),
                       MaximumIdBytes, &message.correlationId, &result.error))
        return result;

    if (!parseMessageType(typeText, &message.type)
        || !parseModule(senderText, &message.sender)
        || !parseModule(recipientText, &message.recipient))
    {
        result.error = QStringLiteral("Frame contains an unknown message type or module.");
        return result;
    }

    if (!object.value(QStringLiteral("payload")).isObject())
    {
        result.error = QStringLiteral("Frame payload must be a JSON object.");
        return result;
    }
    message.payload = object.value(QStringLiteral("payload")).toObject();

    if (!validateMessage(message, &result.error))
        return result;

    result.message = message;
    return result;
}

} // namespace g9::ipc
