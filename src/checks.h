// Проверки сборки без игры.
#pragma once
#include "car.h"

enum class Sev : u8 { Error, Suspicion, InGame };
struct Item { Sev sev; int group; Str what, where; bool hasValue = false; double value = 0; Str unit; bool hasStock = false; double stock = 0; bool hasAt = false; V3 at; Str code, file; int level = -1, lod = 0; };
struct Report {
    Str name, car, folder; Vec<Item> items; Vec<Str> notes; double seconds = 0; int errors = 0, suspicions = 0, game = 0;
    Str text() const; Json json() const;
};
const char* groupName(int g);
const char* sevName(Sev s);
Vec<Str> inGamePlan();
Str valueText(const Item& i);                              // "12.5 мм · у родной 3"
Report runChecks(Build& b, Build* stock);                  // обе сборки должны быть разобраны (decode)

struct LampTris { Vec<Tri> t; Vec<float> u; };             // u: номер диода у вершин
std::map<Str, LampTris> lampTris(const Build& b, int lv = Near, int lod = 0);
double areaOf(const Vec<Tri>& t);

struct DiffResult { Str text; Json json; };
DiffResult compareBuilds(Build& a, Build& b, Build* stock);   // если одна из них родная, проверки не сравниваются
