#include "image_processing.h"

#include <QFile>
#include <QFileDevice>
#include <QColorSpace>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>

#include <algorithm>
#include <utility>

namespace g9::image_processing
{
namespace
{

constexpr int kChannelsPerPixel = 4;
constexpr int kMinimumBrightness = -255;
constexpr int kMaximumBrightness = 255;
constexpr int kMaximumBlurRadius = 64;

ImageResult failure(const QString &message)
{
    return {{}, message};
}

ImageResult success(QImage image)
{
    return {std::move(image), {}};
}

void copyImageProperties(const QImage &source, QImage &destination)
{
    destination.setColorSpace(source.colorSpace());
    destination.setDotsPerMeterX(source.dotsPerMeterX());
    destination.setDotsPerMeterY(source.dotsPerMeterY());
    destination.setDevicePixelRatio(source.devicePixelRatio());

    for (const QString &key : source.textKeys())
    {
        destination.setText(key, source.text(key));
    }
}

QImage rgbaCopy(const QImage &source)
{
    QImage result = source.convertToFormat(QImage::Format_RGBA8888);
    if (!result.isNull())
    {
        copyImageProperties(source, result);
    }
    return result;
}

} // namespace

bool ImageResult::ok() const
{
    return !image.isNull() && error.isEmpty();
}

ImageResult loadImage(const QString &inputPath)
{
    if (inputPath.trimmed().isEmpty())
    {
        return failure(QStringLiteral("The input path is empty."));
    }

    QImageReader reader(inputPath);
    reader.setAutoTransform(true);

    QImage image = reader.read();
    if (image.isNull())
    {
        return failure(
            QStringLiteral("Could not read image '%1': %2")
                .arg(inputPath, reader.errorString()));
    }

    return success(std::move(image));
}

ImageResult grayscale(const QImage &source)
{
    if (source.isNull())
    {
        return failure(QStringLiteral("Cannot process an empty image."));
    }

    QImage result = rgbaCopy(source);
    if (result.isNull())
    {
        return failure(QStringLiteral("Could not allocate the grayscale image."));
    }

    for (int y = 0; y < result.height(); ++y)
    {
        uchar *row = result.scanLine(y);

        for (int x = 0; x < result.width(); ++x)
        {
            uchar *pixel = row + x * kChannelsPerPixel;
            const int red = pixel[0];
            const int green = pixel[1];
            const int blue = pixel[2];

            const uchar gray = static_cast<uchar>(
                (299 * red + 587 * green + 114 * blue + 500) / 1000);

            pixel[0] = gray;
            pixel[1] = gray;
            pixel[2] = gray;
        }
    }

    return success(std::move(result));
}

ImageResult adjustBrightness(const QImage &source, int amount)
{
    if (source.isNull())
    {
        return failure(QStringLiteral("Cannot process an empty image."));
    }

    if (amount < kMinimumBrightness || amount > kMaximumBrightness)
    {
        return failure(QStringLiteral("Brightness must be between -255 and 255."));
    }

    QImage result = rgbaCopy(source);
    if (result.isNull())
    {
        return failure(QStringLiteral("Could not allocate the brightness-adjusted image."));
    }

    for (int y = 0; y < result.height(); ++y)
    {
        uchar *row = result.scanLine(y);

        for (int x = 0; x < result.width(); ++x)
        {
            uchar *pixel = row + x * kChannelsPerPixel;

            for (int channel = 0; channel < 3; ++channel)
            {
                pixel[channel] = static_cast<uchar>(
                    std::clamp(static_cast<int>(pixel[channel]) + amount, 0, 255));
            }
        }
    }

    return success(std::move(result));
}

ImageResult boxBlur(const QImage &source, int radius)
{
    if (source.isNull())
    {
        return failure(QStringLiteral("Cannot process an empty image."));
    }

    if (radius < 1 || radius > kMaximumBlurRadius)
    {
        return failure(QStringLiteral("Blur radius must be between 1 and 64."));
    }

    const QImage input = rgbaCopy(source);
    if (input.isNull())
    {
        return failure(QStringLiteral("Could not allocate the blur input image."));
    }

    QImage horizontal(input.size(), QImage::Format_RGBA8888);
    QImage result(input.size(), QImage::Format_RGBA8888);

    if (horizontal.isNull() || result.isNull())
    {
        return failure(QStringLiteral("Could not allocate the blur output image."));
    }

    copyImageProperties(source, horizontal);
    copyImageProperties(source, result);

    for (int y = 0; y < input.height(); ++y)
    {
        const uchar *sourceRow = input.constScanLine(y);
        uchar *targetRow = horizontal.scanLine(y);

        for (int x = 0; x < input.width(); ++x)
        {
            const int firstX = std::max(0, x - radius);
            const int lastX = std::min(input.width() - 1, x + radius);
            const int sampleCount = lastX - firstX + 1;
            int sums[kChannelsPerPixel] = {0, 0, 0, 0};

            for (int sampleX = firstX; sampleX <= lastX; ++sampleX)
            {
                const uchar *pixel =
                    sourceRow + sampleX * kChannelsPerPixel;

                for (int channel = 0; channel < kChannelsPerPixel; ++channel)
                {
                    sums[channel] += pixel[channel];
                }
            }

            uchar *targetPixel = targetRow + x * kChannelsPerPixel;
            for (int channel = 0; channel < kChannelsPerPixel; ++channel)
            {
                targetPixel[channel] = static_cast<uchar>(
                    (sums[channel] + sampleCount / 2) / sampleCount);
            }
        }
    }

    for (int y = 0; y < input.height(); ++y)
    {
        const int firstY = std::max(0, y - radius);
        const int lastY = std::min(input.height() - 1, y + radius);
        const int sampleCount = lastY - firstY + 1;
        uchar *targetRow = result.scanLine(y);

        for (int x = 0; x < input.width(); ++x)
        {
            int sums[kChannelsPerPixel] = {0, 0, 0, 0};

            for (int sampleY = firstY; sampleY <= lastY; ++sampleY)
            {
                const uchar *sampleRow = horizontal.constScanLine(sampleY);
                const uchar *pixel =
                    sampleRow + x * kChannelsPerPixel;

                for (int channel = 0; channel < kChannelsPerPixel; ++channel)
                {
                    sums[channel] += pixel[channel];
                }
            }

            uchar *targetPixel = targetRow + x * kChannelsPerPixel;
            for (int channel = 0; channel < kChannelsPerPixel; ++channel)
            {
                targetPixel[channel] = static_cast<uchar>(
                    (sums[channel] + sampleCount / 2) / sampleCount);
            }
        }
    }

    return success(std::move(result));
}

bool saveImage(const QImage &image,
               const QString &outputPath,
               QString *error)
{
    if (error != nullptr)
    {
        error->clear();
    }

    const auto fail = [error](const QString &message) {
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };

    if (image.isNull())
    {
        return fail(QStringLiteral("Cannot save an empty image."));
    }

    if (outputPath.trimmed().isEmpty())
    {
        return fail(QStringLiteral("The output path is empty."));
    }

    const QFileInfo outputInfo(outputPath);
    const QByteArray format = outputInfo.suffix().toLatin1().toUpper();

    if (format.isEmpty())
    {
        return fail(QStringLiteral("The output path must include an image extension."));
    }

    QFile outputFile(outputPath);
    if (!outputFile.open(QIODevice::WriteOnly | QIODevice::NewOnly))
    {
        return fail(
            QStringLiteral("Could not create '%1' without overwriting: %2")
                .arg(outputPath, outputFile.errorString()));
    }

    QImageWriter writer(&outputFile, format);
    if (!writer.write(image))
    {
        const QString message =
            QStringLiteral("Could not write image '%1': %2")
                .arg(outputPath, writer.errorString());

        outputFile.close();
        QFile::remove(outputPath);
        return fail(message);
    }

    outputFile.close();
    if (outputFile.error() != QFileDevice::NoError)
    {
        const QString message =
            QStringLiteral("Could not finish writing '%1': %2")
                .arg(outputPath, outputFile.errorString());

        QFile::remove(outputPath);
        return fail(message);
    }

    return true;
}

} // namespace g9::image_processing
