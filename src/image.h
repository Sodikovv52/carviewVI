// Картинки: чтение и запись средствами Windows (WIC), лист наклеек сборки.
#pragma once
#include "base.h"
struct Image { int w = 0, h = 0; Vec<u8> px; };                    // RGBA
bool loadImage(const WStr& path, Image& im, int maxSide = 0);      // maxSide: уменьшить, чтобы не держать лишнее в памяти
bool savePng(const WStr& path, const Image& im);
struct Sheet { int size = 0; Vec<Vec<u8>> mip; };                  // BC1, блоки по порядку
bool loadSheet(const WStr& ctex, Sheet& s);
