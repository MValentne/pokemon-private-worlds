#ifndef PPW_APPLICATION_AUDIO_OUTPUT_H
#define PPW_APPLICATION_AUDIO_OUTPUT_H

#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>

#include <algorithm>
#include <memory>
#include <vector>

// Reproduce el sonido del emulador. Sin dispositivo de audio, no hace nada.
class AudioOutput {
public:
    static constexpr unsigned kRate = 48000;

    void push(const std::vector<int16_t>& samples) {
        if (samples.empty() || !open()) return;
        // Solo cuadros estéreo completos; lo que no entra se descarta para no
        // acumular retraso.
        const qint64 bytes = std::min<qint64>(samples.size() * sizeof(int16_t), sink_->bytesFree()) & ~qint64(3);
        if (bytes > 0) device_->write(reinterpret_cast<const char*>(samples.data()), bytes);
    }

    void stop() {
        device_ = nullptr;
        sink_.reset();
    }

private:
    bool open() {
        if (device_) return true;
        const QAudioDevice output = QMediaDevices::defaultAudioOutput();
        if (output.isNull()) return false;
        QAudioFormat format;
        format.setSampleRate(kRate);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Int16);
        sink_ = std::make_unique<QAudioSink>(output, format);
        sink_->setBufferSize(kRate / 10 * 4); // 100 ms
        device_ = sink_->start();
        return device_ != nullptr;
    }

    std::unique_ptr<QAudioSink> sink_;
    QIODevice* device_ = nullptr;
};

#endif // PPW_APPLICATION_AUDIO_OUTPUT_H
