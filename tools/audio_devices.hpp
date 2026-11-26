#pragma once
#include <QStringList>
#include <vector>
#include <windows.h>
#include <cfgmgr32.h>

namespace cst {
struct AudioEndpoint {
    QString name;
    QString id;
    GUID container{};
};

std::vector<AudioEndpoint> captureEndpoints();
QStringList matchingAudioInputs(DEVINST camera, const std::vector<AudioEndpoint>& endpoints);
}
