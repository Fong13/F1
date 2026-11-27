#pragma once

#include "Academy.h"
#include "Data.h"
#include "TransferMarket.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <string>
#include <vector>

// Doc 1 so nguyen tu cin va bo phan con lai cua dong (ky tu '\n'),
// de lan doc/getline tiep theo (vd. pauseScreen trong main) khong bi troi.
// Chi gan vao 'out' khi doc thanh cong.
inline bool readIntLine(int& out) {
    int tmp = 0;
    if (std::cin >> tmp) {
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        out = tmp;
        return true;
    }
    if (std::cin.eof()) return false;
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return false;
}

// ============================================================
// TIER 1: WEEKLY / BETWEEN-RACE R&D & COST CAP MANAGEMENT
// ============================================================
enum class UpgradeFocus {
    AeroSmall = 1,
    AeroMajor,
    PaceEngine,
    Reliability,
    DevFacility,
    CrashReserve
};

inline std::string applyRnDUpgrade(TeamData& team, UpgradeFocus focus, std::mt19937& rng) {
    double cost = 0.0;
    switch (focus) {
    case UpgradeFocus::AeroSmall:    cost = 4.5; break;
    case UpgradeFocus::AeroMajor:    cost = 9.0; break;
    case UpgradeFocus::PaceEngine:   cost = 6.5; break;
    case UpgradeFocus::Reliability:  cost = 5.0; break;
    case UpgradeFocus::DevFacility:  cost = 7.5; break;
    case UpgradeFocus::CrashReserve: cost = 4.0; break;
    }

    if (team.budgetRemainingM < cost) {
        return "Insufficient Cost Cap room ($" + std::to_string(static_cast<int>(cost * 10) / 10.0).substr(0, 4) + "M needed).";
    }

    team.budgetRemainingM -= cost;
    if (focus == UpgradeFocus::CrashReserve) {
        team.crashReserveM += 4.0;
        return "Added $4.0M to Crash & Repair Reserve.";
    }

    // Success probability scales with DEV & INF
    double successRate = std::clamp(0.45 + (team.dev - 70) * 0.012 + (team.inf - 70) * 0.006, 0.35, 0.94);
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    double r = roll(rng);

    if (focus == UpgradeFocus::AeroSmall) {
        if (r < successRate) {
            team.aero = std::min(99, team.aero + 1);
            return "Small Aero package worked! AERO +1 (now " + std::to_string(team.aero) + ").";
        }
        return "Small Aero package delivered neutral correlation (AERO unchanged at " + std::to_string(team.aero) + ").";
    }

    if (focus == UpgradeFocus::AeroMajor) {
        if (r < successRate * 0.85) {
            team.aero = std::min(99, team.aero + 3);
            return "MAJOR Aero breakthrough! AERO +3 (now " + std::to_string(team.aero) + ").";
        }
        else if (r < successRate + 0.10) {
            team.aero = std::min(99, team.aero + 2);
            return "Major Aero upgrade mostly worked: AERO +2 (now " + std::to_string(team.aero) + ").";
        }
        else {
            // Low DEV risk: slow-corner imbalance
            team.aero = std::min(99, team.aero + 1);
            team.pace = std::max(60, team.pace - 1);
            return "Major Aero caused slow-corner imbalance! AERO +1, but PACE -1.";
        }
    }

    if (focus == UpgradeFocus::PaceEngine) {
        if (r < successRate) {
            team.pace = std::min(99, team.pace + 2);
            return "Powertrain/Drivability update succeeded! PACE +2 (now " + std::to_string(team.pace) + ").";
        }
        team.pace = std::min(99, team.pace + 1);
        return "Powertrain update yielded partial gain: PACE +1 (now " + std::to_string(team.pace) + ").";
    }

    if (focus == UpgradeFocus::Reliability) {
        if (r < successRate + 0.05) {
            team.rel = std::min(99, team.rel + 2);
            return "Component durability reinforced! REL +2 (now " + std::to_string(team.rel) + ").";
        }
        team.rel = std::min(99, team.rel + 1);
        return "Minor reliability patch applied: REL +1 (now " + std::to_string(team.rel) + ").";
    }

    // DevFacility
    team.dev = std::min(99, team.dev + 2);
    return "Wind-tunnel / CFD tools upgraded! DEV +2 (now " + std::to_string(team.dev) + ").";
}

inline void simulateAIRacePrep(std::vector<TeamData>& allTeams, size_t playerIdx, std::mt19937& rng) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    for (size_t i = 0; i < allTeams.size(); ++i) {
        if (i == playerIdx) continue;
        TeamData& ai = allTeams[i];
        ai.fp1UsedThisRace = false;
        ai.scoutedThisRace = false;
        ai.setupBonus = getMentorshipSetupBonus(ai);

        if (ai.budgetRemainingM >= 6.5 && roll(rng) < 0.65) {
            // AI upgrades its weakest car/ops stat
            if (ai.rel < 80) applyRnDUpgrade(ai, UpgradeFocus::Reliability, rng);
            else if (ai.aero <= ai.pace) applyRnDUpgrade(ai, UpgradeFocus::AeroSmall, rng);
            else applyRnDUpgrade(ai, UpgradeFocus::PaceEngine, rng);
        }
        if (!ai.academy.empty() && ai.budgetRemainingM >= 1.5 && roll(rng) < 0.25) {
            runFP1Session(ai, 0, rng);
        }
    }
}

// ============================================================
// TIER 2: RACE WEEKEND SIMULATOR (QUALIFYING + LAP-BY-LAP)
// ============================================================
enum class TireCompound { Soft, Medium, Hard, Inter, Wet };
enum class PaceMode { Push, Manage, Save };

inline std::string tireName(TireCompound c) {
    switch (c) {
    case TireCompound::Soft: return "S";
    case TireCompound::Medium: return "M";
    case TireCompound::Hard: return "H";
    case TireCompound::Inter: return "I";
    case TireCompound::Wet: return "W";
    }
    return "M";
}

struct RaceCarState {
    size_t teamIdx = 0;
    int seat = 1; // 1 or 2
    std::string teamName;
    std::string driverName;
    const DriverStats* driver = nullptr;
    const TeamData* team = nullptr;

    double qualiScore = 0.0;
    double qualiBestLapSec = 0.0;
    int gridPos = 0;

    TireCompound tire = TireCompound::Medium;
    PaceMode mode = PaceMode::Manage;
    double tireWear = 0.0; // 0 (fresh) to 100 (destroyed)
    double totalTimeSec = 0.0;
    int pitStops = 0;
    bool dnf = false;
    std::string dnfReason;
};

// --- Helpers for realistic lap-time-based qualifying ---

// Base qualifying lap time (seconds) for a "reference car" around 90 OVR
// Lower is faster. Teams are separated by ~0.1-0.5s per OVR point difference.
// Real F1: pole ~1:16-1:30 depending on circuit; we normalise to a delta model.
inline double calcRawLapTime(const TeamData& t, const DriverStats& d, const Track& track,
                              bool wet, double& outTeamOvrForNoise) {
    // Car contribution: blend of aero-sensitive and straight-line pace
    double carPerf = track.aeroWeight * t.aero + (1.0 - track.aeroWeight) * t.pace;
    // Driver contribution in qualifying: heavily QUAL-weighted
    double drvPerf = 0.72 * d.qual + 0.20 * d.effectiveCons() + 0.08 * d.composure;
    // Setup bonus from veteran mentorship / FP1
    double setup = t.setupBonus + getMentorshipSetupBonus(t);
    // Combined OVR proxy (0-99 scale)
    double combined = 0.58 * carPerf + 0.38 * drvPerf + 0.04 * setup;
    outTeamOvrForNoise = combined;

    // Wet penalty / bonus based on COMPOSURE
    double wetDelta = wet ? std::clamp((80.0 - d.composure) * 0.06, -1.5, 2.5) : 0.0;

    // Convert OVR proxy to lap time:
    // A combined score of 99 -> ~0.0s delta, 80 -> ~2.0s delta off reference
    // Real F1 pole-to-last gap is ~3-5 s on most tracks (P1 vs P20)
    double lapTimeDelta = (99.0 - combined) * 0.14 + wetDelta;
    return track.referencePoleSec + lapTimeDelta;
}

// Noise sigma scales inversely with team quality:
// Top teams (OVR 95+) are very consistent; backmarkers are more random (~2x spread).
// In real F1, Mercedes/RBR rarely miss Q3; Haas/Williams regularly go out in Q1.
inline double qualiNoiseSigma(double teamOvr, bool wet) {
    // 95+ OVR -> sigma ~0.10s; 80 OVR -> sigma ~0.28s; wet adds ~50% scatter
    double base = std::clamp(0.08 + (95.0 - teamOvr) * 0.011, 0.08, 0.32);
    return wet ? base * 1.55 : base;
}

// Three-segment qualifying (Q1/Q2/Q3 knockout format):
// Q1: all 22 cars, bottom 6 eliminated (P17-22)
// Q2: 16 cars, bottom 6 eliminated (P11-16)
// Q3: top 10 fight for pole
inline std::vector<RaceCarState> runQualifying(
    const std::vector<TeamData>& allTeams,
    const Track& track,
    bool wetQuali,
    std::mt19937& rng
) {
    // Build initial entry list
    std::vector<RaceCarState> entry;
    entry.reserve(allTeams.size() * 2);

    for (size_t i = 0; i < allTeams.size(); ++i) {
        const TeamData& t = allTeams[i];
        for (int seat = 1; seat <= 2; ++seat) {
            const DriverStats& d = (seat == 1) ? t.driver1 : t.driver2;
            RaceCarState car;
            car.teamIdx = i;
            car.seat = seat;
            car.teamName = t.name;
            car.driverName = d.name;
            car.driver = &d;
            car.team = &t;
            car.tire = wetQuali ? TireCompound::Inter : TireCompound::Soft;
            entry.push_back(car);
        }
    }

    int totalCars = static_cast<int>(entry.size()); // typically 22
    // Knockout thresholds (scale gracefully if fewer/more teams)
    int q2Cut = std::max(totalCars - 6, totalCars * 3 / 4);  // bottom ~6 out in Q1
    int q3Cut = std::max(q2Cut - 6, 10);                      // bottom ~6 out in Q2
    int poleGroup = std::min(q3Cut, 10);                       // top 10 in Q3

    auto runSegment = [&](std::vector<RaceCarState>& active, bool isFinalQ3) {
        for (auto& car : active) {
            double teamOvr = 0.0;
            double base = calcRawLapTime(*car.team, *car.driver, track, wetQuali, teamOvr);
            double sigma = qualiNoiseSigma(teamOvr, wetQuali);

            // Each car gets 2 flying laps; take the best
            std::normal_distribution<double> lap_noise(0.0, sigma);
            double lap1 = base + lap_noise(rng);
            double lap2 = base + lap_noise(rng);
            // Q3 extra push: drivers extract slightly more (like a final flying lap)
            if (isFinalQ3) {
                // Simulate a final heroic lap - small extra reduction probability
                std::uniform_real_distribution<double> heroRoll(0.0, 1.0);
                if (heroRoll(rng) < 0.45) lap2 -= std::abs(lap_noise(rng)) * 0.3;
            }
            double bestLap = std::min(lap1, lap2);
            car.qualiScore = -bestLap; // best lap; negate so higher = faster
            car.qualiBestLapSec = bestLap; // store actual qualifying lap time
        }
        std::sort(active.begin(), active.end(), [](const RaceCarState& a, const RaceCarState& b) {
            return a.qualiScore > b.qualiScore; // best lap first
        });
    };

    // Q1
    std::vector<RaceCarState> q1 = entry;
    runSegment(q1, false);

    // Assign Q1 elimination grid positions (last positions)
    std::vector<RaceCarState> finalGrid;
    finalGrid.resize(totalCars);
    int eliminatedPos = totalCars; // fill from back
    for (int i = q2Cut; i < totalCars && i < static_cast<int>(q1.size()); ++i) {
        q1[i].gridPos = eliminatedPos--;
        finalGrid[q1[i].gridPos - 1] = q1[i];
    }

    // Q2
    std::vector<RaceCarState> q2(q1.begin(), q1.begin() + std::min(q2Cut, static_cast<int>(q1.size())));
    runSegment(q2, false);

    for (int i = poleGroup; i < q2Cut && i < static_cast<int>(q2.size()); ++i) {
        q2[i].gridPos = eliminatedPos--;
        finalGrid[q2[i].gridPos - 1] = q2[i];
    }

    // Q3
    std::vector<RaceCarState> q3(q2.begin(), q2.begin() + std::min(poleGroup, static_cast<int>(q2.size())));
    runSegment(q3, true);

    for (int i = 0; i < static_cast<int>(q3.size()); ++i) {
        q3[i].gridPos = i + 1;
        finalGrid[i] = q3[i];
    }

    // Assign staggered race launch offset (gap at lights-out)
    for (auto& car : finalGrid) {
        // Offset: each grid slot ~0.1s behind (car length + reaction stagger)
        car.totalTimeSec = static_cast<double>(car.gridPos - 1) * 0.12;
    }
    return finalGrid;
}

inline void performPitStop(RaceCarState& car, TireCompound nextTire, std::mt19937& rng) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    // Base pit loss ~21.5s, improved by PIT rating; small chance of slow pit stop
    double basePitLoss = 22.8 - (car.team->pit - 75) * 0.08;
    double errorChance = std::clamp(0.18 - car.team->pit * 0.0017, 0.015, 0.14);
    if (roll(rng) < errorChance) {
        basePitLoss += 3.0 + roll(rng) * 5.0; // Wheel gun / release delay
    }
    car.totalTimeSec += basePitLoss;
    car.tire = nextTire;
    car.tireWear = 0.0;
    car.pitStops += 1;
}

inline TireCompound chooseIdealTireForStint(int lapsLeft, bool raining) {
    if (raining) return TireCompound::Inter;
    if (lapsLeft <= 16) return TireCompound::Soft;
    if (lapsLeft <= 30) return TireCompound::Medium;
    return TireCompound::Hard;
}

inline void awardChampionshipPoints(std::vector<TeamData>& allTeams, const std::vector<RaceCarState>& results) {
    static constexpr int f1Points[10] = { 25, 18, 15, 12, 10, 8, 6, 4, 2, 1 };
    for (size_t pos = 0; pos < results.size() && pos < 10; ++pos) {
        if (results[pos].dnf) continue;
        int pts = f1Points[pos];
        TeamData& t = allTeams[results[pos].teamIdx];
        t.constructorPoints += pts;
        if (results[pos].seat == 1) t.driver1Points += pts;
        else t.driver2Points += pts;
    }
}

inline void printRaceStandingsSnapshot(const std::vector<RaceCarState>& order, int lap, int totalLaps, bool raining, bool safetyCar, size_t playerIdx) {
    std::cout << "\n--- Lap " << lap << "/" << totalLaps
        << (raining ? " [RAIN]" : " [DRY]")
        << (safetyCar ? " [SAFETY CAR]" : "") << " ---\n";
    double leaderTime = 0.0;
    for (const auto& c : order) {
        if (!c.dnf) { leaderTime = c.totalTimeSec; break; }
    }
    int shown = 0;
    for (size_t i = 0; i < order.size(); ++i) {
        const auto& c = order[i];
        bool isPlayer = (c.teamIdx == playerIdx);
        if (i < 10 || isPlayer) {
            std::cout << (isPlayer ? ">> " : "   ")
                << "P" << std::setw(2) << (i + 1) << " "
                << std::left << std::setw(12) << c.driverName
                << std::setw(14) << ("(" + c.teamName + ")");
            if (c.dnf) {
                std::cout << "DNF (" << c.dnfReason << ")\n";
            }
            else {
                double gap = c.totalTimeSec - leaderTime;
                std::cout << std::right << std::setw(7) << std::fixed << std::setprecision(1)
                    << (i == 0 ? 0.0 : gap) << "s"
                    << " | Tire: " << tireName(c.tire) << " (" << static_cast<int>(100.0 - c.tireWear) << "%)"
                    << " | Pits: " << c.pitStops << "\n";
            }
            ++shown;
        }
    }
    (void)shown;
}

inline std::vector<RaceCarState> simulateRaceWeekend(
    std::vector<TeamData>& allTeams,
    size_t playerIdx,
    const Track& track,
    bool interactive,
    std::mt19937& rng
) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    bool raining = roll(rng) < (track.rainChance * 0.5);

    std::vector<RaceCarState> cars = runQualifying(allTeams, track, raining, rng);

    if (interactive) {
        // ---- Display Q1/Q2/Q3 results ----
        int totalCars = static_cast<int>(cars.size());
        int q2Start = std::max(totalCars - 6, totalCars * 3 / 4); // P(q2Start+1) onwards eliminated in Q1
        int q3Start = std::max(q2Start - 6, 10);                   // P(q3Start+1) onwards eliminated in Q2

        auto lapStr = [](double t) -> std::string {
            int m = static_cast<int>(t) / 60;
            double s = t - m * 60.0;
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d:%06.3f", m, s);
            return buf;
        };

        std::cout << "\n=== QUALIFYING: " << track.name << (raining ? " [WET]" : " [DRY]") << " ===\n";

        std::cout << "\n  [Q3 - TOP 10 SHOOTOUT]\n";
        double pole = cars[0].qualiBestLapSec;
        for (int i = 0; i < q3Start && i < totalCars; ++i) {
            const auto& c = cars[i];
            bool isPlayer = (c.teamIdx == playerIdx);
            double gap = c.qualiBestLapSec - pole;
            std::cout << (isPlayer ? ">>" : "  ")
                      << " P"  << std::setw(2) << c.gridPos << " "
                      << std::left << std::setw(13) << c.driverName
                      << std::setw(14) << ("(" + c.teamName + ")")
                      << lapStr(c.qualiBestLapSec)
                      << (i == 0 ? " [POLE]" : "  +" + std::to_string(static_cast<int>(gap * 1000)) + "ms")
                      << "\n";
        }

        std::cout << "\n  [Q2 eliminated - P" << (q3Start + 1) << " to P" << q2Start << "]\n";
        for (int i = q3Start; i < q2Start && i < totalCars; ++i) {
            const auto& c = cars[i];
            bool isPlayer = (c.teamIdx == playerIdx);
            std::cout << (isPlayer ? ">>" : "  ")
                      << " P"  << std::setw(2) << c.gridPos << " "
                      << std::left << std::setw(13) << c.driverName
                      << " (" << c.teamName << ")"
                      << "  " << lapStr(c.qualiBestLapSec) << "\n";
        }

        std::cout << "\n  [Q1 eliminated - P" << (q2Start + 1) << " to P" << totalCars << "]\n";
        for (int i = q2Start; i < totalCars; ++i) {
            const auto& c = cars[i];
            bool isPlayer = (c.teamIdx == playerIdx);
            std::cout << (isPlayer ? ">>" : "  ")
                      << " P"  << std::setw(2) << c.gridPos << " "
                      << std::left << std::setw(13) << c.driverName
                      << " (" << c.teamName << ")"
                      << "  " << lapStr(c.qualiBestLapSec) << "\n";
        }

        std::cout << "\nChoose Race Control Mode:\n"
            << "1. Interactive Strategy (control Push/Manage/Save & Pit Calls every stint / SC / Rain)\n"
            << "2. Auto-Manage via Team STRAT (" << allTeams[playerIdx].strat << ")\n"
            << "Choice: ";
        int modeChoice = 2;
        if (readIntLine(modeChoice) && modeChoice == 1) {
            interactive = true;
        }
        else {
            interactive = false;
        }
    }

    if (interactive) {
        std::cout << "Starting tire for both " << allTeams[playerIdx].name
            << " cars (1=Soft, 2=Medium, 3=Hard" << (raining ? ", 4=Inter" : "") << "): ";
        int tChoice = raining ? 4 : 2;
        if (readIntLine(tChoice)) {
            TireCompound chosen = TireCompound::Medium;
            if (tChoice == 1) chosen = TireCompound::Soft;
            else if (tChoice == 2) chosen = TireCompound::Medium;
            else if (tChoice == 3) chosen = TireCompound::Hard;
            else if (tChoice == 4) chosen = TireCompound::Inter;
            for (auto& c : cars) {
                if (c.teamIdx == playerIdx) c.tire = chosen;
            }
        }
    }
    else {
        for (auto& c : cars) {
            if (!raining) {
                c.tire = (c.gridPos <= 10) ? TireCompound::Medium : TireCompound::Hard;
            }
        }
    }

    bool safetyCar = false;
    int safetyCarLapsLeft = 0;
    int nextPromptLap = 10;

    for (int lap = 1; lap <= track.laps; ++lap) {
        // Dynamic Weather transitions
        if (!raining && roll(rng) < track.rainChance / track.laps * 1.4) {
            raining = true;
            if (interactive) {
                std::cout << "\n[WEATHER ALERT - Lap " << lap << "] Rain has started falling!\n";
                nextPromptLap = lap;
            }
        }
        else if (raining && roll(rng) < 0.04) {
            raining = false;
            if (interactive) {
                std::cout << "\n[WEATHER ALERT - Lap " << lap << "] Track is drying out!\n";
                nextPromptLap = lap;
            }
        }

        // Safety Car state
        if (safetyCar) {
            if (--safetyCarLapsLeft <= 0) safetyCar = false;
        }
        else if (lap > 1 && lap < track.laps - 2 && roll(rng) < track.safetyCarChance) {
            safetyCar = true;
            safetyCarLapsLeft = 3;
            if (interactive) {
                std::cout << "\n[SAFETY CAR - Lap " << lap << "] Incident on track! Cheap pit window open.\n";
                nextPromptLap = lap;
            }
        }

        // Player strategy prompt at stints, SC, or weather shifts
        if (interactive && lap >= nextPromptLap && lap < track.laps) {
            std::sort(cars.begin(), cars.end(), [](const RaceCarState& a, const RaceCarState& b) {
                if (a.dnf != b.dnf) return !a.dnf;
                return a.totalTimeSec < b.totalTimeSec;
                });
            printRaceStandingsSnapshot(cars, lap, track.laps, raining, safetyCar, playerIdx);

            std::cout << "\nStrategy Action: 1=Keep Running, 2=Set Pace (Push/Manage/Save), 3=Pit Car 1, 4=Pit Car 2, 5=Double-Stack Pit, 6=Auto-Finish\nChoice: ";
            int act = 1;
            if (!readIntLine(act)) {
                act = 6;
            }
            if (act == 6) {
                interactive = false;
            }
            else if (act == 2) {
                std::cout << "Pace Mode (1=Push, 2=Manage, 3=Save): ";
                int pm = 2;
                readIntLine(pm);
                PaceMode newMode = (pm == 1) ? PaceMode::Push : (pm == 3 ? PaceMode::Save : PaceMode::Manage);
                for (auto& c : cars) {
                    if (c.teamIdx == playerIdx) c.mode = newMode;
                }
            }
            else if (act == 3 || act == 4 || act == 5) {
                std::cout << "Next Tire (1=Soft, 2=Medium, 3=Hard, 4=Inter): ";
                int nt = raining ? 4 : 2;
                readIntLine(nt);
                TireCompound nextT = (nt == 1) ? TireCompound::Soft : (nt == 3 ? TireCompound::Hard : (nt == 4 ? TireCompound::Inter : TireCompound::Medium));
                for (auto& c : cars) {
                    if (c.teamIdx == playerIdx && !c.dnf) {
                        if (act == 5 || (act == 3 && c.seat == 1) || (act == 4 && c.seat == 2)) {
                            performPitStop(c, nextT, rng);
                        }
                    }
                }
            }
            nextPromptLap = lap + 10;
        }

        // Simulate one lap for all cars
        for (auto& c : cars) {
            if (c.dnf) continue;

            // AI / Auto strategy decision (influenced by STRAT)
            bool isPlayerManual = (interactive && c.teamIdx == playerIdx);
            if (!isPlayerManual) {
                int lapsLeft = track.laps - lap;
                bool wrongWeatherTire = (raining && c.tire != TireCompound::Inter && c.tire != TireCompound::Wet)
                    || (!raining && (c.tire == TireCompound::Inter || c.tire == TireCompound::Wet));
                double stratAwareness = std::clamp(0.55 + (c.team->strat - 70) * 0.015, 0.50, 0.98);
                bool needWearPit = (c.tireWear >= 72.0 && lapsLeft > 4)
                    || (safetyCar && c.tireWear >= 48.0 && lapsLeft > 8 && roll(rng) < stratAwareness);

                if ((wrongWeatherTire && roll(rng) < stratAwareness) || needWearPit) {
                    performPitStop(c, chooseIdealTireForStint(lapsLeft, raining), rng);
                }

                if (c.tireWear > 60.0) c.mode = PaceMode::Save;
                else if (lapsLeft <= 8 && c.tireWear < 45.0) c.mode = PaceMode::Push;
                else c.mode = PaceMode::Manage;
            }

            // Base lap time calculation
            double carSpeed = track.aeroWeight * c.team->aero + (1.0 - track.aeroWeight) * c.team->pace;
            double driverSpeed = 0.65 * c.driver->race + 0.35 * c.driver->qual;
            double setupEdge = c.team->setupBonus + getMentorshipSetupBonus(*c.team);

            double tireGripBonus = 0.0;
            double baseWearPerLap = 2.6 * track.tireWearRate;
            switch (c.tire) {
            case TireCompound::Soft:   tireGripBonus = 0.85; baseWearPerLap *= 1.45; break;
            case TireCompound::Medium: tireGripBonus = 0.45; baseWearPerLap *= 1.00; break;
            case TireCompound::Hard:   tireGripBonus = 0.10; baseWearPerLap *= 0.68; break;
            case TireCompound::Inter:  tireGripBonus = raining ? 0.60 : -2.20; baseWearPerLap *= (raining ? 0.90 : 2.10); break;
            case TireCompound::Wet:    tireGripBonus = raining ? 0.40 : -3.00; baseWearPerLap *= (raining ? 0.80 : 2.50); break;
            }
            if (raining && c.tire != TireCompound::Inter && c.tire != TireCompound::Wet) {
                tireGripBonus -= 3.8; // Slicks in rain lose huge lap time
            }

            double modeDelta = 0.0;
            double modeWearMult = 1.0;
            double modeRiskMult = 1.0;
            if (c.mode == PaceMode::Push) {
                modeDelta = -0.35; modeWearMult = 1.35; modeRiskMult = 1.50;
            }
            else if (c.mode == PaceMode::Save) {
                modeDelta = +0.30; modeWearMult = 0.72; modeRiskMult = 0.65;
            }

            double wearPenalty = (c.tireWear > 65.0) ? (c.tireWear - 65.0) * 0.08 : (c.tireWear * 0.015);
            std::normal_distribution<double> lapNoise(0.0, 0.25 + (100 - c.driver->effectiveCons()) * 0.008);

            double lapTime = 90.0
                - (carSpeed - 80.0) * 0.085
                - (driverSpeed - 80.0) * 0.065
                - setupEdge * 0.06
                - tireGripBonus
                + wearPenalty
                + modeDelta
                + lapNoise(rng);

            if (safetyCar) {
                lapTime = 118.0; // Pack bunched behind Safety Car
                modeWearMult *= 0.25;
            }

            c.totalTimeSec += lapTime;
            c.tireWear = std::min(100.0, c.tireWear + baseWearPerLap * modeWearMult);

            // Random Events: Mechanical DNF (REL) & Driver Error/Crash (CONS + COMPOSURE)
            double mechFailProb = std::clamp((100.0 - c.team->rel) * 0.00018 * modeRiskMult, 0.0002, 0.009);
            if (roll(rng) < mechFailProb) {
                c.dnf = true;
                c.dnfReason = "Mechanical";
                continue;
            }

            double rainRisk = raining ? 1.5 : 1.0;
            double crashProb = std::clamp((200.0 - c.driver->effectiveCons() - c.driver->composure) * 0.00009 * modeRiskMult * rainRisk, 0.0001, 0.008);
            if (!safetyCar && roll(rng) < crashProb) {
                c.dnf = true;
                c.dnfReason = "Crash";
                // Deduct crash repair from Crash Reserve
                double repairCost = 1.5 + roll(rng) * 1.5;
                TeamData& teamRef = allTeams[c.teamIdx];
                if (teamRef.crashReserveM >= repairCost) {
                    teamRef.crashReserveM -= repairCost;
                }
                else {
                    double overflow = repairCost - teamRef.crashReserveM;
                    teamRef.crashReserveM = 0.0;
                    teamRef.budgetRemainingM = std::max(0.0, teamRef.budgetRemainingM - overflow);
                }
            }
        }
    }

    // Final classification
    std::sort(cars.begin(), cars.end(), [](const RaceCarState& a, const RaceCarState& b) {
        if (a.dnf != b.dnf) return !a.dnf;
        return a.totalTimeSec < b.totalTimeSec;
        });

    awardChampionshipPoints(allTeams, cars);

    // Clear per-race flags & tick rookie nerves slowly across races
    for (auto& t : allTeams) {
        t.fp1UsedThisRace = false;
        t.scoutedThisRace = false;
        t.setupBonus = 0.0;
        if (t.driver1.rookieNerves > 0 && roll(rng) < 0.45) t.driver1.rookieNerves -= 1;
        if (t.driver2.rookieNerves > 0 && roll(rng) < 0.45) t.driver2.rookieNerves -= 1;
    }

    return cars;
}

// ============================================================
// TIER 3: END OF SEASON, PRIZE POOL, AGING & REGULATION CYCLES
// ============================================================
inline void runEndOfSeason(
    std::vector<TeamData>& allTeams,
    int seasonNumber,
    std::mt19937& rng
) {
    std::vector<size_t> ranking(allTeams.size());
    std::iota(ranking.begin(), ranking.end(), 0);
    std::sort(ranking.begin(), ranking.end(), [&](size_t a, size_t b) {
        return allTeams[a].constructorPoints > allTeams[b].constructorPoints;
        });

    std::cout << "\n============================================================\n";
    std::cout << "  END OF SEASON " << seasonNumber << " - CONSTRUCTORS' CHAMPIONSHIP\n";
    std::cout << "============================================================\n";

    bool regReset = (seasonNumber % 3 == 0);

    for (size_t pos = 0; pos < ranking.size(); ++pos) {
        TeamData& t = allTeams[ranking[pos]];
        int place = static_cast<int>(pos + 1);

        // Prize money boosts BUD, FIA entry fee scales with points scored
        int prizeBudDelta = (place <= 3) ? 2 : (place <= 6 ? 1 : (place >= 10 ? -1 : 0));
        double entryFeePenalty = t.constructorPoints * 0.01;
        t.bud = std::clamp(t.bud + prizeBudDelta, 65, 99);

        std::cout << "#" << std::setw(2) << place << " " << std::left << std::setw(14) << t.name
            << " | Pts: " << std::setw(4) << t.constructorPoints
            << " | OVR: " << calculateTeamOVR(t).ovr
            << " | BUD " << (prizeBudDelta >= 0 ? "+" : "") << prizeBudDelta << "\n";

        // Driver development & aging
        auto notes = processEndOfSeasonDrivers(t, rng);
        for (const auto& note : notes) {
            std::cout << "    * [Pipeline] " << note << "\n";
        }

        // Reset seasonal points & recalculate next season Cost Cap budget
        t.constructorPoints = 0;
        t.driver1Points = 0;
        t.driver2Points = 0;
        initTeamBudgetFromRating(t);
        t.budgetRemainingM = std::max(20.0, t.budgetRemainingM - entryFeePenalty);

        // Periodic Regulation Cycle every 3 seasons narrows AERO/PACE dominance
        if (regReset) {
            t.aero = static_cast<int>(std::lround(t.aero * 0.75 + 80 * 0.25));
            t.pace = static_cast<int>(std::lround(t.pace * 0.75 + 80 * 0.25));
            t.rel = std::max(70, t.rel - 2);
        }
    }

    if (regReset) {
        std::cout << "\n[FIA REGULATION RESET] New technical rules took effect! Car AERO/PACE gaps compressed and reliability reset slightly.\n";
    }
}

// ============================================================
// GUI-FRIENDLY STEP-BY-STEP SESSION & SEASON SUMMARY API
// ============================================================
struct RaceSession {
    Track track;
    size_t playerIdx = 0;
    std::vector<RaceCarState> qualiGrid;
    std::vector<RaceCarState> cars;
    int currentLap = 0;
    bool qualiWet = false;
    bool raining = false;
    bool safetyCar = false;
    int safetyCarLapsLeft = 0;
    bool started = false;
    bool finished = false;
    bool autoManagePlayer = false;
    std::vector<std::string> eventLog;
};

inline std::string formatLapTimeStr(double sec) {
    int m = static_cast<int>(sec) / 60;
    double s = sec - m * 60.0;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d:%06.3f", m, s);
    return std::string(buf);
}

inline RaceSession initRaceSession(
    const std::vector<TeamData>& allTeams,
    size_t playerIdx,
    const Track& track,
    std::mt19937& rng
) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    RaceSession s;
    s.track = track;
    s.playerIdx = playerIdx;
    s.raining = roll(rng) < (track.rainChance * 0.5);
    s.qualiWet = s.raining;
    s.qualiGrid = runQualifying(allTeams, track, s.qualiWet, rng);
    s.cars = s.qualiGrid;
    s.eventLog.push_back("Qualifying completed at " + track.name + (s.qualiWet ? " [WET]" : " [DRY]") + ".");
    if (!s.qualiGrid.empty()) {
        s.eventLog.push_back("POLE: " + s.qualiGrid[0].driverName + " (" + s.qualiGrid[0].teamName + ") - " + formatLapTimeStr(s.qualiGrid[0].qualiBestLapSec));
    }
    return s;
}

inline void beginRaceLightsOut(RaceSession& s, TireCompound car1Tire, TireCompound car2Tire) {
    if (s.started) return;
    for (auto& c : s.cars) {
        if (c.teamIdx == s.playerIdx) {
            c.tire = (c.seat == 1) ? car1Tire : car2Tire;
        } else if (!s.raining) {
            c.tire = (c.gridPos <= 10) ? TireCompound::Medium : TireCompound::Hard;
        } else {
            c.tire = TireCompound::Inter;
        }
    }
    s.started = true;
    s.eventLog.push_back("LIGHTS OUT AND AWAY WE GO! (" + std::to_string(s.track.laps) + " laps)");
}

inline void stepRaceOneLap(RaceSession& s, std::vector<TeamData>& allTeams, std::mt19937& rng) {
    if (!s.started || s.finished) return;
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    s.currentLap += 1;
    int lap = s.currentLap;

    // Weather transitions
    if (!s.raining && roll(rng) < s.track.rainChance / s.track.laps * 1.4) {
        s.raining = true;
        s.eventLog.push_back("[Lap " + std::to_string(lap) + "] WEATHER: Rain started falling!");
    } else if (s.raining && roll(rng) < 0.04) {
        s.raining = false;
        s.eventLog.push_back("[Lap " + std::to_string(lap) + "] WEATHER: Track is drying out!");
    }

    // Safety Car state
    if (s.safetyCar) {
        if (--s.safetyCarLapsLeft <= 0) {
            s.safetyCar = false;
            s.eventLog.push_back("[Lap " + std::to_string(lap) + "] Safety Car IN this lap.");
        }
    } else if (lap > 1 && lap < s.track.laps - 2 && roll(rng) < s.track.safetyCarChance) {
        s.safetyCar = true;
        s.safetyCarLapsLeft = 3;
        s.eventLog.push_back("[Lap " + std::to_string(lap) + "] SAFETY CAR DEPLOYED! Cheap pit window open.");
    }

    for (auto& c : s.cars) {
        if (c.dnf) continue;

        bool isPlayerManual = (!s.autoManagePlayer && c.teamIdx == s.playerIdx);
        if (!isPlayerManual) {
            int lapsLeft = s.track.laps - lap;
            bool wrongWeatherTire = (s.raining && c.tire != TireCompound::Inter && c.tire != TireCompound::Wet)
                || (!s.raining && (c.tire == TireCompound::Inter || c.tire == TireCompound::Wet));
            double stratAwareness = std::clamp(0.55 + (c.team->strat - 70) * 0.015, 0.50, 0.98);
            bool needWearPit = (c.tireWear >= 72.0 && lapsLeft > 4)
                || (s.safetyCar && c.tireWear >= 48.0 && lapsLeft > 8 && roll(rng) < stratAwareness);

            if ((wrongWeatherTire && roll(rng) < stratAwareness) || needWearPit) {
                TireCompound nextT = chooseIdealTireForStint(lapsLeft, s.raining);
                performPitStop(c, nextT, rng);
                if (c.teamIdx == s.playerIdx) {
                    s.eventLog.push_back("[Lap " + std::to_string(lap) + "] " + c.driverName + " pitted for " + tireName(nextT));
                }
            }

            if (c.tireWear > 60.0) c.mode = PaceMode::Save;
            else if (lapsLeft <= 8 && c.tireWear < 45.0) c.mode = PaceMode::Push;
            else c.mode = PaceMode::Manage;
        }

        double carSpeed = s.track.aeroWeight * c.team->aero + (1.0 - s.track.aeroWeight) * c.team->pace;
        double driverSpeed = 0.65 * c.driver->race + 0.35 * c.driver->qual;
        double setupEdge = c.team->setupBonus + getMentorshipSetupBonus(*c.team);

        double tireGripBonus = 0.0;
        double baseWearPerLap = 2.6 * s.track.tireWearRate;
        switch (c.tire) {
        case TireCompound::Soft:   tireGripBonus = 0.85; baseWearPerLap *= 1.45; break;
        case TireCompound::Medium: tireGripBonus = 0.45; baseWearPerLap *= 1.00; break;
        case TireCompound::Hard:   tireGripBonus = 0.10; baseWearPerLap *= 0.68; break;
        case TireCompound::Inter:  tireGripBonus = s.raining ? 0.60 : -2.20; baseWearPerLap *= (s.raining ? 0.90 : 2.10); break;
        case TireCompound::Wet:    tireGripBonus = s.raining ? 0.40 : -3.00; baseWearPerLap *= (s.raining ? 0.80 : 2.50); break;
        }
        if (s.raining && c.tire != TireCompound::Inter && c.tire != TireCompound::Wet) {
            tireGripBonus -= 3.8;
        }

        double modeDelta = 0.0;
        double modeWearMult = 1.0;
        double modeRiskMult = 1.0;
        if (c.mode == PaceMode::Push) {
            modeDelta = -0.35; modeWearMult = 1.35; modeRiskMult = 1.50;
        } else if (c.mode == PaceMode::Save) {
            modeDelta = +0.30; modeWearMult = 0.72; modeRiskMult = 0.65;
        }

        double wearPenalty = (c.tireWear > 65.0) ? (c.tireWear - 65.0) * 0.08 : (c.tireWear * 0.015);
        std::normal_distribution<double> lapNoise(0.0, 0.25 + (100 - c.driver->effectiveCons()) * 0.008);

        double lapTime = (s.track.referencePoleSec + 3.0)
            - (carSpeed - 80.0) * 0.085
            - (driverSpeed - 80.0) * 0.065
            - setupEdge * 0.06
            - tireGripBonus
            + wearPenalty
            + modeDelta
            + lapNoise(rng);

        if (s.safetyCar) {
            lapTime = s.track.referencePoleSec + 28.0;
            modeWearMult *= 0.25;
        }

        c.totalTimeSec += lapTime;
        c.tireWear = std::min(100.0, c.tireWear + baseWearPerLap * modeWearMult);

        double mechFailProb = std::clamp((100.0 - c.team->rel) * 0.00018 * modeRiskMult, 0.0002, 0.009);
        if (roll(rng) < mechFailProb) {
            c.dnf = true;
            c.dnfReason = "Mechanical";
            s.eventLog.push_back("[Lap " + std::to_string(lap) + "] DNF: " + c.driverName + " (" + c.teamName + ") - Mechanical");
            continue;
        }

        double rainRisk = s.raining ? 1.5 : 1.0;
        double crashProb = std::clamp((200.0 - c.driver->effectiveCons() - c.driver->composure) * 0.00009 * modeRiskMult * rainRisk, 0.0001, 0.008);
        if (!s.safetyCar && roll(rng) < crashProb) {
            c.dnf = true;
            c.dnfReason = "Crash";
            double repairCost = 1.5 + roll(rng) * 1.5;
            TeamData& teamRef = allTeams[c.teamIdx];
            if (teamRef.crashReserveM >= repairCost) {
                teamRef.crashReserveM -= repairCost;
            } else {
                double overflow = repairCost - teamRef.crashReserveM;
                teamRef.crashReserveM = 0.0;
                teamRef.budgetRemainingM = std::max(0.0, teamRef.budgetRemainingM - overflow);
            }
            s.eventLog.push_back("[Lap " + std::to_string(lap) + "] CRASH: " + c.driverName + " (" + c.teamName + ")! Repair $" + formatMillions(repairCost) + "M");
        }
    }

    std::sort(s.cars.begin(), s.cars.end(), [](const RaceCarState& a, const RaceCarState& b) {
        if (a.dnf != b.dnf) return !a.dnf;
        return a.totalTimeSec < b.totalTimeSec;
    });

    if (s.currentLap >= s.track.laps) {
        s.finished = true;
        awardChampionshipPoints(allTeams, s.cars);
        for (auto& t : allTeams) {
            t.fp1UsedThisRace = false;
        t.scoutedThisRace = false;
            t.setupBonus = 0.0;
            if (t.driver1.rookieNerves > 0 && roll(rng) < 0.45) t.driver1.rookieNerves -= 1;
            if (t.driver2.rookieNerves > 0 && roll(rng) < 0.45) t.driver2.rookieNerves -= 1;
        }
        if (!s.cars.empty()) {
            s.eventLog.push_back("CHECKERED FLAG! Winner: " + s.cars[0].driverName + " (" + s.cars[0].teamName + ")");
        }
    }
}

// ============================================================
// QUICK SIM RACE — OVR-based fast result generator (no lap-by-lap)
// ============================================================
// Produces realistic race results based on team/driver OVR with random variance.
// Top OVR teams consistently finish top 5, but upsets can happen.
// DNF probability scaled by REL and driver CONS/COMPOSURE.
// Returns sorted results vector (position order).
struct QuickRaceResult {
    std::string driverName;
    std::string teamName;
    size_t teamIdx = 0;
    int seat = 1;
    int position = 0;
    double performanceScore = 0.0;
    bool dnf = false;
    std::string dnfReason;
};

inline std::vector<QuickRaceResult> quickSimRace(
    std::vector<TeamData>& allTeams,
    const Track& track,
    std::mt19937& rng
) {
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    bool raining = roll(rng) < (track.rainChance * 0.5);

    std::vector<QuickRaceResult> results;
    results.reserve(allTeams.size() * 2);

    for (size_t i = 0; i < allTeams.size(); ++i) {
        const TeamData& t = allTeams[i];
        TeamRating tr = calculateTeamOVR(t);
        double trackFit = track.aeroWeight * t.aero + (1.0 - track.aeroWeight) * t.pace;
        double setupEdge = t.setupBonus + getMentorshipSetupBonus(t);

        for (int seat = 1; seat <= 2; ++seat) {
            const DriverStats& d = (seat == 1) ? t.driver1 : t.driver2;
            QuickRaceResult r;
            r.driverName = d.name;
            r.teamName = t.name;
            r.teamIdx = i;
            r.seat = seat;

            // ---- OVR-Driven Performance Score ----
            // Primary anchor is official Team OVR + Individual Driver OVR + Track Aero/Pace fit
            double drvInd = calcDriverIndividual(d);
            double composureBonus = raining ? d.composure * 0.04 : d.composure * 0.012;
            double opsBonus = (t.strat - 80) * 0.10 + (t.pit - 80) * 0.06;
            double baseScore = 0.55 * static_cast<double>(tr.ovr)
                             + 0.25 * drvInd
                             + 0.20 * trackFit
                             + 0.35 * setupEdge
                             + composureBonus
                             + opsBonus;

            // ---- OVR-Scaled Random Variance ----
            // Higher OVR teams are tighter/more consistent; lower OVR teams have wider variance
            double sigma = std::clamp(0.75 + (95.0 - static_cast<double>(tr.ovr)) * 0.09, 0.55, 3.6);
            if (raining) sigma *= 1.55; // rain increases chaos

            std::normal_distribution<double> noise(0.0, sigma);
            r.performanceScore = baseScore + noise(rng);

            // ---- DNF Probability ----
            // Mechanical failure: based on REL (over entire race, not per-lap)
            double mechDNFProb = std::clamp((100.0 - t.rel) * 0.004, 0.005, 0.12);
            if (roll(rng) < mechDNFProb) {
                r.dnf = true;
                r.dnfReason = "Mechanical";
            }

            // Driver crash: based on CONS + COMPOSURE, rain worsens
            if (!r.dnf) {
                double rainMult = raining ? 1.6 : 1.0;
                double crashProb = std::clamp((200.0 - d.effectiveCons() - d.composure) * 0.0005 * rainMult, 0.002, 0.08);
                if (roll(rng) < crashProb) {
                    r.dnf = true;
                    r.dnfReason = "Crash";
                    // Deduct crash repair cost
                    double repairCost = 1.5 + roll(rng) * 1.5;
                    TeamData& teamRef = allTeams[i];
                    if (teamRef.crashReserveM >= repairCost) {
                        teamRef.crashReserveM -= repairCost;
                    } else {
                        double overflow = repairCost - teamRef.crashReserveM;
                        teamRef.crashReserveM = 0.0;
                        teamRef.budgetRemainingM = std::max(0.0, teamRef.budgetRemainingM - overflow);
                    }
                }
            }

            results.push_back(std::move(r));
        }
    }

    // Sort: non-DNF first by descending performance score, then DNFs
    std::sort(results.begin(), results.end(), [](const QuickRaceResult& a, const QuickRaceResult& b) {
        if (a.dnf != b.dnf) return !a.dnf;
        return a.performanceScore > b.performanceScore;
    });

    // Assign finishing positions
    for (size_t i = 0; i < results.size(); ++i) {
        results[i].position = static_cast<int>(i + 1);
    }

    // Award championship points (same F1 top-10 system)
    static constexpr int f1Points[10] = { 25, 18, 15, 12, 10, 8, 6, 4, 2, 1 };
    for (size_t pos = 0; pos < results.size() && pos < 10; ++pos) {
        if (results[pos].dnf) continue;
        int pts = f1Points[pos];
        TeamData& t = allTeams[results[pos].teamIdx];
        t.constructorPoints += pts;
        if (results[pos].seat == 1) t.driver1Points += pts;
        else t.driver2Points += pts;
    }

    // Clear per-race flags & tick rookie nerves
    for (auto& t : allTeams) {
        t.fp1UsedThisRace = false;
        t.scoutedThisRace = false;
        t.setupBonus = 0.0;
        if (t.driver1.rookieNerves > 0 && roll(rng) < 0.45) t.driver1.rookieNerves -= 1;
        if (t.driver2.rookieNerves > 0 && roll(rng) < 0.45) t.driver2.rookieNerves -= 1;
    }

    return results;
}

struct SeasonRowSummary {
    std::string teamName;
    int place = 0;
    int points = 0;
    int ovrAfter = 0;
    int budDelta = 0;
    std::vector<std::string> pipelineNotes;
};

struct DriverSeasonSummary {
    int place = 0;
    std::string driverName;
    std::string teamName;
    int points = 0;
    int ovr = 0;
};

struct SeasonSummary {
    int seasonNumber = 1;
    bool regReset = false;
    std::vector<SeasonRowSummary> rows;
    std::vector<DriverSeasonSummary> driverRows;
    std::vector<std::string> transferNotes;
};

inline SeasonSummary runEndOfSeasonSummary(
    std::vector<TeamData>& allTeams,
    int seasonNumber,
    std::mt19937& rng
) {
    SeasonSummary sum;
    sum.seasonNumber = seasonNumber;
    sum.regReset = (seasonNumber % 3 == 0);

    // Collect Drivers' Championship standings BEFORE points are reset
    for (const auto& t : allTeams) {
        sum.driverRows.push_back({0, t.driver1.name, t.name, t.driver1Points, static_cast<int>(std::lround(calcDriverIndividual(t.driver1)))});
        sum.driverRows.push_back({0, t.driver2.name, t.name, t.driver2Points, static_cast<int>(std::lround(calcDriverIndividual(t.driver2)))});
    }
    std::sort(sum.driverRows.begin(), sum.driverRows.end(), [](const DriverSeasonSummary& a, const DriverSeasonSummary& b) {
        if (a.points != b.points) return a.points > b.points;
        return a.ovr > b.ovr;
    });
    for (size_t i = 0; i < sum.driverRows.size(); ++i) {
        sum.driverRows[i].place = static_cast<int>(i + 1);
    }

    std::vector<size_t> ranking(allTeams.size());
    std::iota(ranking.begin(), ranking.end(), 0);
    std::sort(ranking.begin(), ranking.end(), [&](size_t a, size_t b) {
        return allTeams[a].constructorPoints > allTeams[b].constructorPoints;
    });

    for (size_t pos = 0; pos < ranking.size(); ++pos) {
        TeamData& t = allTeams[ranking[pos]];
        int place = static_cast<int>(pos + 1);
        int prizeBudDelta = (place <= 3) ? 2 : (place <= 6 ? 1 : (place >= 10 ? -1 : 0));
        double entryFeePenalty = t.constructorPoints * 0.01;
        t.bud = std::clamp(t.bud + prizeBudDelta, 65, 99);

        SeasonRowSummary row;
        row.teamName = t.name;
        row.place = place;
        row.points = t.constructorPoints;
        row.budDelta = prizeBudDelta;
        row.pipelineNotes = processEndOfSeasonDrivers(t, rng);

        t.constructorPoints = 0;
        t.driver1Points = 0;
        t.driver2Points = 0;
        initTeamBudgetFromRating(t);
        t.budgetRemainingM = std::max(20.0, t.budgetRemainingM - entryFeePenalty);

        if (sum.regReset) {
            t.aero = static_cast<int>(std::lround(t.aero * 0.75 + 80 * 0.25));
            t.pace = static_cast<int>(std::lround(t.pace * 0.75 + 80 * 0.25));
            t.rel = std::max(70, t.rel - 2);
        }

        row.ovrAfter = calculateTeamOVR(t).ovr;
        sum.rows.push_back(std::move(row));
    }

    // Run Silly Season (contract expiry, renewals, AI driver transfers)
    sum.transferNotes = runEndOfSeasonTransferMarket(allTeams, rng);

    return sum;
}
