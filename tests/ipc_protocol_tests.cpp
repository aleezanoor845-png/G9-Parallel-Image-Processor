#include "common/ipc_protocol.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>

using namespace g9::ipc;

namespace
{

int failures = 0;

void expect(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

JobDescriptor exampleJob()
{
    return {
        QStringLiteral("job-17"),
        QStringLiteral("/tmp/input.png"),
        QStringLiteral("/tmp/output.png"),
        ImageOperation::Blur,
        2,
        17
    };
}

IpcMessage jobSubmitMessage()
{
    IpcMessage message;
    message.type = MessageType::JobSubmitted;
    message.sender = Module::Coordinator;
    message.recipient = Module::ProcessEngine;
    message.correlationId = QStringLiteral("job-17");
    message.payload.insert(
        QStringLiteral("job"),
        jobDescriptorToJson(exampleJob()));
    return message;
}

void testJobDescriptor()
{
    const JobDescriptor original = exampleJob();
    const QJsonObject json = jobDescriptorToJson(original);

    JobDescriptor decoded;
    QString error;
    expect(jobDescriptorFromJson(json, &decoded, &error),
           "valid job descriptor decodes");
    expect(decoded.jobId == original.jobId
               && decoded.inputPath == original.inputPath
               && decoded.outputPath == original.outputPath
               && decoded.operation == original.operation
               && decoded.parameter == original.parameter
               && decoded.submittedOrder == original.submittedOrder,
           "job descriptor fields round-trip");

    JobDescriptor invalid = original;
    invalid.inputPath = invalid.outputPath;
    expect(!validateJobDescriptor(invalid, &error),
           "job descriptor rejects identical input and output paths");

    invalid = original;
    invalid.operation = ImageOperation::Blur;
    invalid.parameter = 0;
    expect(!validateJobDescriptor(invalid, &error),
           "job descriptor rejects an invalid blur radius");
}

void testMessageRoundTrip()
{
    QString error;
    const QByteArray frame = encodeMessage(jobSubmitMessage(), &error);
    expect(!frame.isEmpty(), "valid job.submit message encodes");
    expect(frame.endsWith('\n'), "encoded message is newline terminated");

    const DecodeResult decoded = decodeMessage(frame);
    expect(decoded.ok(), "encoded message decodes");
    if (decoded.ok())
    {
        expect(decoded.message.version == ProtocolVersion,
               "protocol version survives round-trip");
        expect(decoded.message.type == MessageType::JobSubmitted,
               "message type survives round-trip");
        expect(decoded.message.sender == Module::Coordinator
                   && decoded.message.recipient == Module::ProcessEngine,
               "module routing survives round-trip");
        expect(decoded.message.correlationId == QStringLiteral("job-17"),
               "correlation ID survives round-trip");
    }
}

void testValidation()
{
    QString error;

    IpcMessage progress;
    progress.type = MessageType::JobProgress;
    progress.sender = Module::ProcessEngine;
    progress.recipient = Module::Coordinator;
    progress.correlationId = QStringLiteral("job-17");
    progress.payload.insert(QStringLiteral("progress"), 101);
    expect(encodeMessage(progress, &error).isEmpty(),
           "progress greater than 100 is rejected");

    QByteArray malformed("{not-json}\n");
    expect(!decodeMessage(malformed).ok(),
           "malformed JSON is rejected");

    IpcMessage oversized = progress;
    oversized.payload.insert(QStringLiteral("progress"), 50);
    oversized.payload.insert(QStringLiteral("extra"),
                             QString(5000, QLatin1Char('x')));
    expect(encodeMessage(oversized, &error).isEmpty(),
           "messages larger than the frame limit are rejected");

    QByteArray valid = encodeMessage(jobSubmitMessage(), &error);
    QJsonObject envelope =
        QJsonDocument::fromJson(valid.left(valid.size() - 1)).object();
    envelope.insert(QStringLiteral("version"), 2);
    const QByteArray unsupportedVersion =
        QJsonDocument(envelope).toJson(QJsonDocument::Compact) + '\n';
    expect(!decodeMessage(unsupportedVersion).ok(),
           "unsupported protocol versions are rejected");
}

void testBatchAndPerformanceMessages()
{
    const JobDescriptor job = exampleJob();

    QJsonObject jobEntry{
        {QStringLiteral("job"), jobDescriptorToJson(job)},
        {QStringLiteral("processing_ms"), 12}
    };
    QJsonArray jobs;
    jobs.append(jobEntry);

    IpcMessage batch;
    batch.type = MessageType::BatchSubmitted;
    batch.sender = Module::ThreadPoolEngine;
    batch.recipient = Module::BatchPipeline;
    batch.correlationId = QStringLiteral("batch-3");
    batch.payload = {
        {QStringLiteral("batch_id"), QStringLiteral("batch-3")},
        {QStringLiteral("jobs"), jobs}
    };

    QString error;
    expect(!encodeMessage(batch, &error).isEmpty(),
           "valid batch.submit message encodes");

    IpcMessage performance;
    performance.type = MessageType::PerformanceSummary;
    performance.sender = Module::ProcessEngine;
    performance.recipient = Module::Coordinator;
    performance.correlationId = QStringLiteral("experiment-1");
    performance.payload = {
        {QStringLiteral("metric"), QStringLiteral("completion_time")},
        {QStringLiteral("unit"), QStringLiteral("ms")},
        {QStringLiteral("points"), QJsonArray{
            QJsonObject{{QStringLiteral("x"), 4}, {QStringLiteral("y"), 125.5}}
        }}
    };

    expect(!encodeMessage(performance, &error).isEmpty(),
           "valid performance summary encodes");
}

} // namespace

int main()
{
    testJobDescriptor();
    testMessageRoundTrip();
    testValidation();
    testBatchAndPerformanceMessages();

    if (failures != 0)
    {
        std::cerr << failures << " IPC protocol test(s) failed.\n";
        return 1;
    }

    std::cout << "All IPC protocol tests passed.\n";
    return 0;
}
