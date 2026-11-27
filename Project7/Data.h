#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

constexpr double COST_CAP_MILLIONS = 215.0;
constexpr int NUM_MAIN_RACES = 10; // Compact F1 calendar (10 iconic circuits per season)

enum class JuniorStage {
    F3,
    F2,
    Reserve,
    F1Main
};

enum class CareerTrajectory {
    Normal,
    Breakout,
    Bust
};

struct DriverStats {
    std::string name;
    int age = 25;
    int qual = 80;
    int race = 80;
    int cons = 80;

    // Junior / pipeline & psychological attributes
    int pot = 85;          // 70-98 ceiling
    int learn = 50;        // 0-100 growth speed
    int composure = 80;    // 0-100 pressure handling (wheel-to-wheel, rain, late race)
    int backing = 40;      // 0-100 financial sponsor backing

    double salaryM = 5.0;  // Annual salary in $M (counts toward Cost Cap management)
    int contractYears = 2; // Remaining contract duration in seasons (0 = expiring)
    JuniorStage stage = JuniorStage::F1Main;
    CareerTrajectory trajectory = CareerTrajectory::Normal;

    int seasonsInF1 = 3;
    int racesDriven = 50;
    int fp1Sessions = 0;
    int rookieNerves = 0;  // Debut CONS penalty (decays with F1 races)
    bool stagnated = false;

    int effectiveCons() const {
        return std::clamp(cons - rookieNerves, 40, 99);
    }

    bool isVeteran() const {
        return age >= 29 || (seasonsInF1 >= 5 && cons >= 84);
    }

    bool isRookieOrJunior() const {
        return age <= 22 || seasonsInF1 <= 1 || rookieNerves > 0;
    }
};

struct TeamData {
    std::string name;
    DriverStats driver1;
    DriverStats driver2;

    // Financial & Facilities
    int bud = 80;
    int inf = 80;
    int eng = 80;

    // Car & R&D
    int aero = 80;
    int pace = 80;
    int dev = 80;

    // Operations & Strategy
    int strat = 80;
    int pit = 80;
    int rel = 80;

    // Season management state (Tier 1 & Tier 3)
    double budgetRemainingM = COST_CAP_MILLIONS;
    double crashReserveM = 12.0;
    double setupBonus = 0.0;        // Accumulated from FP1 & Veteran+Rookie mentorship
    bool fp1UsedThisRace = false;
    bool scoutedThisRace = false;
    int scoutLevel = 1;             // 1..5 Scouting department tier
    int constructorPoints = 0;
    int driver1Points = 0;
    int driver2Points = 0;
    std::vector<DriverStats> academy;
    std::vector<DriverStats> scoutPool;
};

struct TeamRating {
    double fin = 0.0;
    double car = 0.0;
    double drv1 = 0.0;
    double drv2 = 0.0;
    double drv = 0.0;
    double ops = 0.0;
    double baseOvr = 0.0;
    int synergy = 0;
    int ovr = 0;
};

struct Track {
    std::string name;
    int laps = 50;
    double aeroWeight = 0.5;   // 0.0 = pure straight-line speed (Monza), 1.0 = high-downforce corners (Monaco)
    double tireWearRate = 1.0; // Multiplier for tire degradation
    double rainChance = 0.15;  // Probability of rain during weekend
    double safetyCarChance = 0.03; // Per-lap SC probability
    double referencePoleSec = 90.0; // Real-world approximate pole lap time (s) for display
};

inline double calcDriverIndividual(const DriverStats& d) {
    return 0.40 * d.qual + 0.40 * d.race + 0.20 * d.effectiveCons();
}

inline int calcSynergy(const TeamData& team, double car, double drv, double ops) {
    double maxPillar = std::max({car, drv, ops});
    double minPillar = std::min({car, drv, ops});
    double pillarSpread = maxPillar - minPillar;

    int minSub = std::min({
        team.aero, team.pace, team.dev,
        team.driver1.qual, team.driver1.race, team.driver1.effectiveCons(),
        team.driver2.qual, team.driver2.race, team.driver2.effectiveCons(),
        team.strat, team.pit, team.rel
    });
    double bottleneckGap = maxPillar - static_cast<double>(minSub);

    if (bottleneckGap >= 14.0 || pillarSpread >= 11.0) {
        return -2;
    }
    if (bottleneckGap >= 8.5 || pillarSpread >= 7.5) {
        return -1;
    }
    if (pillarSpread <= 3.0 && bottleneckGap <= 5.0) {
        return 2;
    }
    if (pillarSpread <= 5.5 && bottleneckGap <= 8.0) {
        return 1;
    }
    return 0;
}

inline TeamRating calculateTeamOVR(const TeamData& team) {
    TeamRating r;
    r.fin = 0.45 * team.bud + 0.30 * team.inf + 0.25 * team.eng;
    r.car = 0.40 * team.aero + 0.30 * team.pace + 0.30 * team.dev;

    r.drv1 = calcDriverIndividual(team.driver1);
    r.drv2 = calcDriverIndividual(team.driver2);
    r.drv = 0.55 * std::max(r.drv1, r.drv2) + 0.45 * std::min(r.drv1, r.drv2);

    r.ops = 0.40 * team.strat + 0.30 * team.pit + 0.30 * team.rel;
    r.baseOvr = 0.25 * r.fin + 0.30 * r.car + 0.20 * r.drv + 0.25 * r.ops;
    r.synergy = calcSynergy(team, r.car, r.drv, r.ops);
    r.ovr = std::clamp(static_cast<int>(std::lround(r.baseOvr + r.synergy)), 0, 99);
    return r;
}

inline std::vector<TeamData> teams;
inline std::vector<Track> calendar;
inline std::vector<DriverStats> freeAgents;

inline DriverStats makeMainDriver(
    const std::string& name, int age,
    int qual, int race, int cons,
    int pot, int learn, int composure, int backing,
    double salaryM, int seasonsInF1
) {
    DriverStats d;
    d.name = name;
    d.age = age;
    d.qual = qual;
    d.race = race;
    d.cons = cons;
    d.pot = pot;
    d.learn = learn;
    d.composure = composure;
    d.backing = backing;
    d.salaryM = salaryM;
    d.contractYears = 1 + (seasonsInF1 % 3);
    d.stage = JuniorStage::F1Main;
    d.seasonsInF1 = seasonsInF1;
    d.racesDriven = seasonsInF1 * 20;
    return d;
}

inline DriverStats makeJunior(
    const std::string& name, int age, JuniorStage stage,
    int qual, int race, int cons,
    int pot, int learn, int composure, int backing,
    double salaryM
) {
    DriverStats d;
    d.name = name;
    d.age = age;
    d.qual = qual;
    d.race = race;
    d.cons = cons;
    d.pot = std::clamp(pot, 70, 98);
    d.learn = std::clamp(learn, 0, 100);
    d.composure = std::clamp(composure, 0, 100);
    d.backing = std::clamp(backing, 0, 100);
    d.salaryM = salaryM;
    d.stage = stage;
    d.seasonsInF1 = 0;
    d.racesDriven = 0;
    return d;
}

inline void initTeamBudgetFromRating(TeamData& t) {
    // Under $215M Cost Cap: operational baseline + salaries + reserve leaves R&D room.
    // Teams with higher BUD & driver BACKING retain more flexible R&D/crash budget.
    double totalSalaries = t.driver1.salaryM + t.driver2.salaryM;
    double backingBonus = (t.driver1.backing + t.driver2.backing) * 0.08;
    double baseOperations = 110.0 - (t.bud - 80) * 0.25;
    t.crashReserveM = 10.0 + (t.bud - 75) * 0.15;
    t.budgetRemainingM = std::clamp(COST_CAP_MILLIONS - baseOperations - totalSalaries + backingBonus, 25.0, 115.0);
}

inline void loadData() {
    teams.clear();

    auto addTeam = [](const std::string& name,
                      DriverStats d1, DriverStats d2,
                      int bud, int inf, int eng,
                      int aero, int pace, int dev,
                      int strat, int pit, int rel,
                      std::vector<DriverStats> academyPool) {
        TeamData t;
        t.name = name;
        t.driver1 = std::move(d1);
        t.driver2 = std::move(d2);
        t.bud = bud; t.inf = inf; t.eng = eng;
        t.aero = aero; t.pace = pace; t.dev = dev;
        t.strat = strat; t.pit = pit; t.rel = rel;
        t.scoutLevel = (inf >= 93) ? 3 : ((inf >= 84) ? 2 : 1);
        t.academy = std::move(academyPool);
        initTeamBudgetFromRating(t);
        teams.push_back(std::move(t));
    };

    // 11 Teams exact from specification table
    addTeam("Mercedes",
        makeMainDriver("Antonelli", 20, 95, 95, 93, 97, 88, 84, 70, 8.0, 2),
        makeMainDriver("Russell",   28, 95, 95, 93, 95, 45, 91, 65, 22.0, 8),
        98, 97, 98, 96, 97, 95, 93, 93, 93,
        {
            makeJunior("F. Vesti",     24, JuniorStage::Reserve, 80, 81, 79, 86, 68, 78, 55, 1.2),
            makeJunior("D. Beganovic", 22, JuniorStage::F2,      76, 77, 74, 90, 82, 76, 62, 0.8),
            makeJunior("L. Strom",     19, JuniorStage::F3,      72, 71, 69, 88, 86, 72, 50, 0.5)
        });

    addTeam("Ferrari",
        makeMainDriver("Hamilton", 41, 95, 94, 90, 96, 20, 96, 90, 38.0, 19),
        makeMainDriver("Leclerc",  29, 95, 94, 90, 96, 40, 91, 80, 30.0, 8),
        98, 96, 93, 91, 92, 90, 87, 92, 91,
        {
            makeJunior("R. Camara",   21, JuniorStage::F2,      79, 80, 76, 94, 88, 80, 68, 0.9),
            makeJunior("T. Taponen",  20, JuniorStage::F2,      77, 76, 73, 91, 85, 75, 58, 0.7),
            makeJunior("M. Maya",     19, JuniorStage::F3,      71, 72, 70, 85, 79, 74, 52, 0.5)
        });

    addTeam("Red Bull",
        makeMainDriver("Verstappen", 29, 93, 94, 90, 98, 35, 96, 85, 42.0, 11),
        makeMainDriver("Hadjar",     22, 93, 94, 90, 94, 82, 81, 60, 4.5, 2),
        97, 95, 89, 92, 91, 91, 95, 96, 88,
        {
            makeJunior("P. Marti",   21, JuniorStage::F2, 78, 79, 75, 90, 83, 77, 64, 0.8),
            makeJunior("N. Tsolov",  20, JuniorStage::F3, 74, 73, 71, 91, 87, 73, 55, 0.6)
        });

    addTeam("McLaren",
        makeMainDriver("Norris",  27, 92, 92, 90, 95, 48, 89, 78, 26.0, 7),
        makeMainDriver("Piastri", 25, 92, 92, 90, 96, 65, 93, 72, 18.0, 4),
        96, 93, 95, 92, 91, 91, 89, 93, 89,
        {
            makeJunior("A. Dunne",    21, JuniorStage::F2,      78, 77, 73, 92, 86, 74, 60, 0.8),
            makeJunior("U. Ugochukwu",19, JuniorStage::F3,      74, 73, 70, 93, 88, 72, 65, 0.6)
        });

    addTeam("Racing Bulls",
        makeMainDriver("Lawson",   24, 82, 82, 80, 88, 72, 82, 62, 5.0, 3),
        makeMainDriver("Lindblad", 19, 82, 82, 80, 94, 90, 77, 66, 1.5, 1),
        85, 84, 87, 83, 83, 84, 81, 83, 84,
        {
            makeJunior("A. Iwasa",    25, JuniorStage::Reserve, 79, 80, 78, 85, 65, 79, 72, 1.0),
            makeJunior("T. Tramnitz", 22, JuniorStage::F2,      75, 75, 72, 87, 80, 75, 58, 0.7)
        });

    addTeam("Alpine",
        makeMainDriver("Gasly",     30, 82, 81, 79, 87, 40, 86, 70, 10.0, 9),
        makeMainDriver("Colapinto", 23, 82, 81, 79, 89, 81, 79, 84, 3.0, 2),
        86, 84, 91, 81, 82, 80, 79, 80, 81,
        {
            makeJunior("P. Aron",     22, JuniorStage::Reserve, 79, 78, 76, 89, 81, 77, 60, 1.0),
            makeJunior("G. Mini",     21, JuniorStage::F2,      77, 77, 74, 90, 84, 76, 62, 0.8)
        });

    addTeam("Haas",
        makeMainDriver("Bearman", 21, 80, 80, 79, 91, 85, 81, 68, 3.5, 2),
        makeMainDriver("Ocon",    30, 80, 80, 79, 86, 38, 84, 65, 8.5, 9),
        80, 77, 86, 79, 80, 78, 79, 80, 81,
        {
            makeJunior("R. Hirakawa", 32, JuniorStage::Reserve, 76, 78, 81, 80, 42, 84, 75, 1.1),
            makeJunior("K. Wharton",  20, JuniorStage::F3,      72, 72, 70, 86, 82, 74, 54, 0.5)
        });

    addTeam("Audi",
        makeMainDriver("Hulkenberg", 39, 80, 79, 79, 86, 20, 89, 68, 9.0, 13),
        makeMainDriver("Bortoleto",  22, 80, 79, 79, 90, 84, 80, 74, 2.5, 2),
        89, 87, 78, 78, 77, 80, 78, 79, 79,
        {
            makeJunior("Z. Maloney", 23, JuniorStage::Reserve, 76, 77, 75, 85, 74, 76, 65, 0.9),
            makeJunior("L. Fornaroli",22, JuniorStage::F2,     78, 77, 77, 89, 83, 81, 60, 0.7)
        });

    addTeam("Williams",
        makeMainDriver("Sainz", 32, 84, 83, 81, 89, 35, 90, 82, 16.0, 11),
        makeMainDriver("Albon", 30, 84, 83, 81, 87, 42, 87, 74, 10.0, 7),
        82, 79, 88, 77, 78, 76, 78, 79, 76,
        {
            makeJunior("L. Browning",  24, JuniorStage::Reserve, 77, 77, 75, 86, 75, 78, 56, 0.9),
            makeJunior("V. Martins",   25, JuniorStage::F2,      78, 76, 74, 86, 71, 75, 62, 0.8)
        });

    addTeam("Aston Martin",
        makeMainDriver("Alonso", 45, 80, 81, 77, 94, 15, 96, 85, 20.0, 22),
        makeMainDriver("Stroll", 28, 80, 81, 77, 83, 35, 76, 96, 8.0, 9),
        92, 94, 74, 75, 73, 76, 76, 81, 71,
        {
            makeJunior("F. Drugovich", 26, JuniorStage::Reserve, 78, 79, 77, 85, 64, 79, 70, 1.2),
            makeJunior("J. Crawford",  21, JuniorStage::F2,      76, 76, 74, 89, 82, 76, 78, 0.8)
        });

    addTeam("Cadillac",
        makeMainDriver("Perez",  36, 78, 79, 78, 87, 22, 85, 92, 12.0, 15),
        makeMainDriver("Bottas", 37, 78, 79, 78, 88, 22, 87, 70, 10.0, 13),
        84, 78, 82, 71, 72, 72, 74, 75, 75,
        {
            makeJunior("C. Herta",    26, JuniorStage::Reserve, 78, 79, 76, 88, 74, 78, 82, 1.5),
            makeJunior("J. Bennett",  21, JuniorStage::F2,      73, 74, 72, 84, 80, 74, 65, 0.6)
        });

    // 10-race F1 calendar mixing downforce, power, wear, and weather profiles
    // referencePoleSec = approximate real pole lap time (seconds) for the circuit
    calendar = {
        {"Bahrain",     57, 0.45, 1.25, 0.05, 0.025,  87.6},  // ~1:27.6
        {"Jeddah",      50, 0.30, 0.85, 0.03, 0.045,  73.0},  // ~1:13.0
        {"Melbourne",   58, 0.50, 1.00, 0.20, 0.035,  75.0},  // ~1:15.0
        {"Suzuka",      53, 0.70, 1.15, 0.25, 0.030,  76.7},  // ~1:16.7
        {"Monaco",      78, 0.95, 0.65, 0.15, 0.055,  70.3},  // ~1:10.3
        {"Silverstone", 52, 0.65, 1.15, 0.35, 0.030,  85.5},  // ~1:25.5
        {"Spa",         44, 0.45, 1.05, 0.40, 0.035, 103.6},  // ~1:43.6
        {"Monza",       53, 0.15, 0.80, 0.10, 0.025,  79.9},  // ~1:19.9
        {"Singapore",   62, 0.85, 1.10, 0.25, 0.050,  87.3},  // ~1:27.3
        {"Abu Dhabi",   58, 0.55, 0.95, 0.02, 0.020,  82.6}   // ~1:22.6
    };

    // Free Agent Driver Market pool
    freeAgents = {
        makeMainDriver("Y. Tsunoda",    26, 82, 82, 79, 86, 48, 79, 76, 4.5, 5),
        makeMainDriver("J. Doohan",     23, 78, 78, 76, 86, 68, 78, 66, 2.2, 1),
        makeMainDriver("T. Pourchaire", 23, 79, 78, 77, 88, 72, 80, 62, 2.0, 0),
        makeMainDriver("D. Ricciardo",  37, 79, 80, 79, 85, 22, 86, 88, 6.0, 14),
        makeMainDriver("K. Magnussen",  34, 78, 80, 77, 83, 25, 83, 70, 4.0, 10),
        makeMainDriver("Z. Zhou",       27, 77, 78, 80, 82, 42, 81, 86, 3.0, 3),
        makeMainDriver("M. Schumacher", 27, 78, 77, 77, 84, 52, 79, 74, 2.5, 2),
        makeMainDriver("L. Sargeant",   26, 75, 75, 73, 81, 50, 74, 68, 1.5, 2),
        makeMainDriver("P. Fittipaldi", 30, 74, 75, 76, 79, 35, 80, 72, 1.2, 1)
    };
    for (auto& fa : freeAgents) {
        fa.contractYears = 0;
    }
}
// Utility function to compute OVR directly from raw pillar values
inline int computeOVRFromValues(int BUD, int INF, int ENG, int AERO, int PACE, int DEV, int QUAL1, int RACE1, int CONS1, int QUAL2, int RACE2, int CONS2, int STRAT, int PIT, int REL) {
    // Pillar calculations
    double FIN = 0.45 * BUD + 0.30 * INF + 0.25 * ENG;
    double CAR = 0.40 * AERO + 0.30 * PACE + 0.30 * DEV;
    double DRV1 = 0.40 * QUAL1 + 0.40 * RACE1 + 0.20 * CONS1;
    double DRV2 = 0.40 * QUAL2 + 0.40 * RACE2 + 0.20 * CONS2;
    double DRV = 0.55 * std::max(DRV1, DRV2) + 0.45 * std::min(DRV1, DRV2);
    double OPS = 0.40 * STRAT + 0.30 * PIT + 0.30 * REL;
    double baseOVR = 0.25 * FIN + 0.30 * CAR + 0.20 * DRV + 0.25 * OPS;
    // Simple synergy logic (balanced pillars +2, moderate +1, imbalanced -1/-2)
    double maxPillar = std::max({CAR, DRV, OPS});
    double minPillar = std::min({CAR, DRV, OPS});
    double spread = maxPillar - minPillar;
    int synergy = 0;
    if (spread <= 3.0) synergy = 2;
    else if (spread <= 5.5) synergy = 1;
    else if (spread >= 14.0) synergy = -2;
    else if (spread >= 8.5) synergy = -1;
    // Final OVR, rounded and clamped to [0,99]
    int OVR = static_cast<int>(std::lround(baseOVR + synergy));
    OVR = std::clamp(OVR, 0, 99);
    return OVR;
}
