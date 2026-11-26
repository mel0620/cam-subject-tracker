#include "CameraInput.hpp"
#include "frames.hpp"
#include <QCoreApplication>
#include <cstdio>

int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if (args.size()!=3 || (args[1]!="--kill-worker" && args[1]!="--usb-cycle")) return 2;
    const auto channel="CameraRecovery."+QByteArray::number(app.applicationPid());
    qputenv("CST_PROBE_CHANNEL",channel);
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
