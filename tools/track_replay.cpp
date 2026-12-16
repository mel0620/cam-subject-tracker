// Replays numbered frames through the tracker and prints what it followed, one JSON line per frame.
// Usage: track_replay FRAMES_FOLDER FPS FIRST_FRAME X Y   Locks the person at X,Y (0-1).
//        track_replay FRAMES_FOLDER FPS FIRST_FRAME auto  Uses automatic mode.
#include "Director.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    const auto args = app.arguments();
    if (args.size()<5) { std::fputs("Expected: folder fps first-frame x y (or auto)\n",stderr); return 2; }
    try {
        const QDir folder(args[1]);
        const auto names = folder.entryList({"*.jpg","*.png"},QDir::Files,QDir::Name);
        const double fps = args[2].toDouble();
        const bool automatic = args[4]=="auto";
        const QPointF start(args.value(4).toDouble(),args.value(5).toDouble());
        cst::PeopleFinder finder(app.applicationDirPath());
        cst::Framing framing;
        const auto epoch = cst::TrackingClock::now();
        for (int i=args[3].toInt(); i<names.size(); ++i) {
            const QImage image(folder.filePath(names[i]));
            if (image.isNull()) continue;
            const auto time = epoch+std::chrono::milliseconds(std::lround((i+1)*1000/fps));
            QElapsedTimer timer;
            timer.start();
            const auto result = finder.find(image,framing.attention(),time);
            const auto elapsed = timer.elapsed();
            framing.update(result);
            if (!automatic && !framing.manual()) {
                for (const auto& person : result.people)
                    if (person.box.contains(start)) { framing.lock(person,time); break; }
            }
            const bool following = framing.hasTarget(time);
            QJsonArray people;
            for (const auto& person : result.people) people.append(QJsonObject{
                {"box",cst::encodeRect(person.box)},{"track",person.track},{"looks",person.lookCount},
                {"doubtful",person.doubtful},{"crowded",person.crowded},{"confidence",person.confidence},
                {"match",person.look && !framing.memory().empty() ? framing.memory().match(*person.look) : -1}});
            const QJsonObject line{{"frame",i},{"following",following},{"box",cst::encodeRect(framing.target())},
                {"subject",framing.attention().subject},{"searching",framing.attention().searching},
                {"views",int(framing.memory().views().size())},{"ms",double(elapsed)},{"people",people}};
            std::puts(QJsonDocument(line).toJson(QJsonDocument::Compact).constData());
        }
        return 0;
    } catch (const std::exception& e) { std::fprintf(stderr,"%s\n",e.what()); return 1; }
}
