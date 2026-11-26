#ifndef EAGLEEYE_CLASSIFIER_H
#define EAGLEEYE_CLASSIFIER_H

#include <QImage>
#include <QString>
#include <vector>

enum class DigitMode {
    Auto = 0,
    OneDigit = 1,
    TwoDigits = 2,
    ThreeDigits = 3
};

class EagleEyeClassifier {
public:
    EagleEyeClassifier() = default;
    bool loadWeights(const QString &weightsPath);
    bool isLoaded() const { return m_loaded; }

    int predictDigit(const QImage &img, float *confidence = nullptr) const;
    QString predictRound(const QImage &roiImg, int *roundNumber = nullptr, float *avgConf = nullptr,
                         DigitMode mode = DigitMode::Auto) const;
    std::vector<float> forward(const float *input28x28) const;

private:
    bool m_loaded = false;

    std::vector<float> m_conv1_w;
    std::vector<float> m_conv1_b;
    std::vector<float> m_conv2_w;
    std::vector<float> m_conv2_b;
    std::vector<float> m_fc1_w;
    std::vector<float> m_fc1_b;
    std::vector<float> m_fc2_w;
    std::vector<float> m_fc2_b;
};

#endif // EAGLEEYE_CLASSIFIER_H
