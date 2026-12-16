#include "CameraInput.hpp"
#include "frames.hpp"
#include <QCoreApplication>
#include <QFile>
#include <cstdio>

namespace {
constexpr auto TestLink = "test-camera";

int fakeCamera(QCoreApplication& app) {
    const auto args = app.arguments();
    if (args[1] == "--list") {
        if (qEnvironmentVariableIsSet("CST_PROBE_OMIT_CAMERA")) {
            QFile seen(qEnvironmentVariable("CST_PROBE_OMIT_CAMERA"));
            if (!seen.open(QIODevice::WriteOnly)) return 1;
            std::puts(R"({"devices":[]})");
        } else {
            std::puts(R"({"devices":[{"name":"Test camera","link":"test-camera","hardwareKey":"test-hardware"}]})");
        }
        return 0;
    }
    if (args.value(2) != TestLink) return 2;
    cst::Publisher publisher(args.value(3).toStdWString());
    cst::Frame pixels(cst::Pixels, 0xff345678);
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &app, [&] {
        if (publisher.publish(pixels)) {
            std::puts(R"({"frames":1})");
            std::fflush(stdout);
        }
    });
    tick.start(32);
    return app.exec();
}

bool activeShotFollowsTheShotMode(CameraInput& input) {
    if (input.activeShot() != -1) return false;
    for (int slot = 0; slot < 3; ++slot) {
        input.recallShot(slot);
        if (input.activeShot() != slot) return false;
    }
    input.recallShot(3);
    if (input.activeShot() != 2) return false;
    input.holdShot();
    if (input.activeShot() != -1) return false;
    input.recallShot(1);
    input.resumeTracking();
    if (input.activeShot() != -1) return false;
    input.recallShot(0);
    return input.activeShot() == 0;
}

int checkRefresh(QCoreApplication& app, const QByteArray& channel) {
    QTemporaryDir fixture;
    if (!fixture.isValid()) return 1;
    const auto marker = fixture.filePath("scan-called");
    CameraInput input(CameraInput::Startup::Temporary, nullptr, app.applicationFilePath());
    cst::Reader reader(QString::fromUtf8(channel).toStdWString());
    cst::Frame pixels(cst::Pixels);
    cst::FrameInfo before{};
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &app, [&] {
        if (!input.active() && !input.devices().isEmpty()) input.selectCamera(TestLink);
        cst::FrameInfo current{};
        if (reader.read(pixels, current) != cst::ReadResult::live || input.status() != "Camera live") return;
        if (!before.sequence) {
            before = current;
            qputenv("CST_PROBE_OMIT_CAMERA", marker.toUtf8());
            input.refresh();
        } else if (QFile::exists(marker) && current.sequence >= before.sequence + 35) {
            if (current.epoch != before.epoch || input.preferred() != TestLink || input.devices().size() != 1) {
                app.exit(3);
                return;
            }
            std::puts("PASS: capture kept publishing through an empty device refresh.");
            const bool followed = activeShotFollowsTheShotMode(input);
            input.stop();
            if (!followed || input.activeShot() != -1) {
                std::fputs("The active shot did not follow the shot mode.\n", stderr);
                app.exit(4);
                return;
            }
            app.exit(0);
        }
    });
    poll.start(60);
    QTimer::singleShot(7000, &app, [&] {
        std::fprintf(stderr, "Empty device refresh interrupted capture: %s\n", input.status().toUtf8().constData());
        app.exit(1);
    });
    return app.exec();
}
}

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    const auto mode = args.value(1);
    if (mode == "--list" || mode == "--capture") return fakeCamera(app);
    const auto channel="CameraRecovery."+QByteArray::number(app.applicationPid());
    qputenv("CST_PROBE_CHANNEL",channel);
    if (mode == "--check-refresh") return checkRefresh(app, channel);
    if (args.size()!=3 || (mode!="--kill-worker" && mode!="--usb-cycle")) return 2;
    CameraInput input(CameraInput::Startup::Temporary);
    cst::Reader reader(QString::fromUtf8(channel).toStdWString());
    cst::Frame frame(cst::Pixels);
    int phase=0;
    quint64 epoch{};
    QString chosen;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&app,[&] {
        if (phase==0) {
            QStringList ids;
            for (auto row : input.devices()) if (row.toMap()["name"].toString()==args[2]) ids << row.toMap()["link"].toString();
            if (ids.size()!=1) return;
            chosen=ids.front(); input.selectCamera(chosen); phase=1;
        }
        cst::FrameInfo info{};
        auto result=reader.read(frame,info);
        if (phase==1 && result==cst::ReadResult::live && input.status()=="Camera live") {
            epoch=info.epoch; phase=2;
            if (args[1]=="--kill-worker") {
                for (auto* child : input.findChildren<QProcess*>())
                    if (child->arguments().value(0)=="--capture") child->kill();
            } else { std::puts("READY: unplug the named USB camera."); std::fflush(stdout); }
        } else if (phase==2 && result==cst::ReadResult::unavailable &&
                   (args[1]=="--kill-worker" || input.status()=="Preferred camera disconnected")) {
            phase=3; std::puts("LOSS: waiting for the preferred camera."); std::fflush(stdout);
        } else if (phase==3 && result==cst::ReadResult::live && epoch!=info.epoch && input.status()=="Camera live") {
            if (input.preferred()!=chosen) { app.exit(3); return; }
            std::puts("PASS: fresh frames from the original camera resumed on the same reader.");
            input.stop(); app.exit(0);
        }
    });
    poll.start(70);
    QTimer::singleShot(args[1]=="--usb-cycle"?180000:25000,&app,[&] {
        std::fprintf(stderr,"Timed out at stage %d: %s\n",phase,input.status().toUtf8().constData()); app.exit(1);
    });
    return app.exec();
}
