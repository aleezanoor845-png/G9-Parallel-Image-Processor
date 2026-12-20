#pragma once

#include <QImage>
#include <QString>

namespace g9::image_processing
{

struct ImageResult
{
    QImage image;
    QString error;

    bool ok() const;
};

ImageResult loadImage(const QString &inputPath);
ImageResult grayscale(const QImage &source);
ImageResult adjustBrightness(const QImage &source, int amount);
ImageResult boxBlur(const QImage &source, int radius = 1);

bool saveImage(const QImage &image,
               const QString &outputPath,
               QString *error = nullptr);

} // namespace g9::image_processing
