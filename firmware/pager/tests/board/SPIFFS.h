#pragma once
#include "FS.h"
namespace fs{struct SPIFFSFS:FS{bool formatted=true;unsigned formats=0;bool begin(bool format=false){if(!formatted&&format){formatted=true;++formats;}return formatted;}bool format(){disk.files.clear();return true;}};}
extern fs::SPIFFSFS SPIFFS;
