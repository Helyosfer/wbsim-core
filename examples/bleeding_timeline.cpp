// bleeding_timeline.cpp — thigh shot through the femoral artery: injury, bleeding sources and a
// blood-loss timeline with and without a tourniquet at 2 minutes.
// This is a model of a population-level mechanism, not a prediction for any individual.
#include "layered_target.h"

#include <cstdio>

int main() {
    using namespace wb;
    const Core core;
    const TissueParams skin = Skin(3), muscle = Muscle(10), femoral = FemoralArtery(16);
    const example::LayeredTarget thigh{{{&skin, 3e-3}, {&muscle, 0.03}, {&femoral, 8e-3}, {&muscle, 0.03}}};

    Options opt;
    opt.maxTissueId = 32;
    const Result r = core.Penetrate(Fmj9(360.0), thigh, {0, 0, 0}, {1, 0, 0}, opt);

    std::vector<const TissueParams*> byId(32, nullptr);
    byId[skin.id] = &skin;
    byId[muscle.id] = &muscle;
    byId[femoral.id] = &femoral;

    const std::vector<OrganDamage> damage = AssessDamage(core.K, r, byId);
    std::printf("Injury (9 mm FMJ, 360 m/s, thigh)\n");
    for (const OrganDamage& d : damage)
        std::printf("  %-16s path %4.1f cm  energy %5.0f J  devitalized %5.1f g\n", d.name, d.path * 100, d.energy,
                    d.devitalizedMass * 1e3);

    const BleedingConstants bc;
    const std::vector<BleedingSource> sources = FindBleedingSources(bc, r, damage, byId);
    for (const BleedingSource& s : sources)
        std::printf("  bleeding source: %-16s %4.0f mL/min%s\n", s.name, s.rate0 * 6e7, s.limb ? " (limb)" : "");

    auto report = [](const char* title, const BleedingTimeline& t) {
        auto mins = [](double s) { return s < 0 ? -1.0 : s / 60.0; };
        std::printf("%s\n  blood volume %.1f L, total loss %.2f L\n", title, t.bloodVolume * 1e3, t.totalLoss * 1e3);
        std::printf("  ATLS class II at %.1f min, class III at %.1f min, class IV at %.1f min (-1 = not reached)\n",
                    mins(t.tClassII), mins(t.tClassIII), mins(t.tClassIV));
    };
    BleedingScenario sc;
    sc.horizon = 3600;
    report("\nNo tourniquet:", SimulateBleeding(bc, sources, sc));
    sc.tourniquetTime = 120;
    report("\nTourniquet at 2 min:", SimulateBleeding(bc, sources, sc));
    return sources.empty() ? 1 : 0;
}
