// Снимок машины без окна.
#pragma once
#include "car.h"
struct ShotArgs { WStr out, photo; int w = 1600, h = 900; std::map<Str, Str> o; };
Str parseShot(const std::map<Str, Str>& o, ShotArgs& a);                                  // пустая строка: всё верно
Str takeShot(const ShotArgs& a, std::shared_ptr<Build> b, std::shared_ptr<Build> c);
