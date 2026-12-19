#include "common/image_processing.h"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

using g9::image_processing::ImageResult;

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

bool sameColor(const QColor &actual,
               int red,
               int green,
               int blue,
               int alpha)
{
    return actual.red() == red
        && actual.green() == green
        && actual.blue() == blue
        && actual.alpha() == alpha;
}

void testGrayscale()
{
    QImage source(3, 1, QImage::Format_RGBA8888);
    source.setPixelColor(0, 0, QColor(255, 0, 0, 77));
    source.setPixelColor(1, 0, QColor(0, 255, 0, 128));
    source.setPixelColor(2, 0, QColor(0, 0, 255, 255));

    const ImageResult result = g9::image_processing::grayscale(source);

    expect(result.ok(), "grayscale accepts a valid image");
    if (!result.ok())
    {
        return;
    }

    expect(result.image.size() == source.size(),
           "grayscale preserves image dimensions");
    expect(sameColor(result.image.pixelColor(0, 0), 76, 76, 76, 77),
           "grayscale converts red using weighted luminance and preserves alpha");
    expect(sameColor(result.image.pixelColor(1, 0), 150, 150, 150, 128),
           "grayscale converts green using weighted luminance");
    expect(sameColor(result.image.pixelColor(2, 0), 29, 29, 29, 255),
           "grayscale converts blue using weighted luminance");
    expect(source.pixelColor(0, 0) == QColor(255, 0, 0, 77),
           "grayscale leaves its input unchanged");
}

void testBrightness()
{
    QImage source(1, 1, QImage::Format_RGBA8888);
    source.setPixelColor(0, 0, QColor(10, 100, 240, 70));

    const ImageResult brighter =
        g9::image_processing::adjustBrightness(source, 50);
    expect(brighter.ok(), "brightness accepts an in-range adjustment");
    if (brighter.ok())
    {
        expect(sameColor(brighter.image.pixelColor(0, 0), 60, 150, 255, 70),
               "brightness adds the offset, clamps color channels, and preserves alpha");
    }

    const ImageResult darker =
        g9::image_processing::adjustBrightness(source, -50);
    expect(darker.ok(), "brightness accepts a negative adjustment");
    if (darker.ok())
    {
        expect(sameColor(darker.image.pixelColor(0, 0), 0, 50, 190, 70),
               "negative brightness clamps at zero and preserves alpha");
    }

    expect(!g9::image_processing::adjustBrightness(source, 256).ok(),
           "brightness rejects values outside the documented range");
}

void testBlur()
{
    QImage source(3, 3, QImage::Format_RGBA8888);
    source.fill(QColor(0, 0, 0, 255));
    source.setPixelColor(1, 1, QColor(255, 255, 255, 255));

    const ImageResult result = g9::image_processing::boxBlur(source, 1);

    expect(result.ok(), "box blur accepts a valid image and radius");
    if (!result.ok())
    {
        return;
    }

    expect(result.image.size() == source.size(),
           "blur preserves image dimensions");
    expect(result.image.pixelColor(1, 1).red() == 28,
           "blur averages the center 3 by 3 neighborhood");
    expect(result.image.pixelColor(0, 0).red() == 64,
           "blur averages available edge pixels without reading outside the image");
    expect(source.pixelColor(1, 1) == QColor(255, 255, 255, 255),
           "blur leaves its input unchanged");
    expect(!g9::image_processing::boxBlur(source, 0).ok(),
           "blur rejects a zero radius");
}

void testLoadAndSave()
{
    QTemporaryDir temporaryDirectory;
    expect(temporaryDirectory.isValid(), "temporary test directory is available");
    if (!temporaryDirectory.isValid())
    {
        return;
    }

    const QString unsupportedPath =
        temporaryDirectory.filePath(QStringLiteral("not-an-image.txt"));

    QFile textFile(unsupportedPath);
    expect(textFile.open(QIODevice::WriteOnly),
           "temporary invalid-image fixture can be created");
    if (textFile.isOpen())
    {
        textFile.write("not an image");
        textFile.close();
    }

    expect(!g9::image_processing::loadImage(unsupportedPath).ok(),
           "invalid image input returns an error");

    const QString emptyInputPath = temporaryDirectory.filePath(
        QStringLiteral("missing.png"));
    expect(!g9::image_processing::loadImage(emptyInputPath).ok(),
           "missing image input returns an error");

    QImage image(2, 2, QImage::Format_RGBA8888);
    image.fill(QColor(12, 34, 56, 255));

    const QString outputPath =
        temporaryDirectory.filePath(QStringLiteral("output.png"));
    QString error;

    expect(g9::image_processing::saveImage(image, outputPath, &error),
           "valid image can be saved");
    expect(error.isEmpty(), "successful save clears the error string");

    const ImageResult loaded = g9::image_processing::loadImage(outputPath);
    expect(loaded.ok(), "saved image can be loaded again");
    if (loaded.ok())
    {
        expect(loaded.image.size() == image.size(),
               "saved image preserves dimensions");
        expect(loaded.image.pixelColor(0, 0) == image.pixelColor(0, 0),
               "saved image preserves pixel data");
    }

    expect(!g9::image_processing::saveImage(image, outputPath, &error),
           "save refuses to overwrite an existing output file");
    expect(!error.isEmpty(), "failed save provides an error message");

    expect(!g9::image_processing::saveImage(
               image,
               temporaryDirectory.filePath(QStringLiteral("no_extension")),
               &error),
           "save rejects output paths without an image extension");
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);

    testGrayscale();
    testBrightness();
    testBlur();
    testLoadAndSave();

    if (failures != 0)
    {
        std::cerr << failures << " image-processing test(s) failed.\n";
        return 1;
    }

    std::cout << "All image-processing tests passed.\n";
    return 0;
}
