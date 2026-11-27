#pragma once

#include "Data.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>

inline int getRetirementRiskPct(int age) {
    if (age < 38) return 0;
    if (age == 38) return 15;
    if (age == 39) return 25;
    if (age == 40) return 40;
    if (age == 41) return 55;
    if (age == 42) return 75;
    if (age <= 44) return 90;
    return 100;
}

inline double calcScoutingFeeM(const DriverStats& d) {
    double base = 0.6 + std::max(0, d.pot - 82) * 0.14 + std::max(0.0, calcDriverIndividual(d) - 72.0) * 0.08;
    if (d.stage == JuniorStage::F2) base += 0.3;
    else if (d.stage == JuniorStage::Reserve) base += 0.5;
    return std::clamp(std::round(base * 10.0) / 10.0, 0.5, 4.5);
}

inline std::string formatMillions(double val) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << val;
    return oss.str();
}

inline std::string stageToString(JuniorStage s) {
    switch (s) {
    case JuniorStage::F3: return "F3";
    case JuniorStage::F2: return "F2";
    case JuniorStage::Reserve: return "Reserve";
    case JuniorStage::F1Main: return "F1 Seat";
    }
    return "Unknown";
}

inline std::string trajectoryToString(CareerTrajectory t) {
    switch (t) {
    case CareerTrajectory::Breakout: return "Breakout";
    case CareerTrajectory::Bust: return "Bust/Stagnated";
    case CareerTrajectory::Normal: return "Steady";
    }
    return "Steady";
}

inline bool hasVeteranRookiePairing(const TeamData& team) {
    bool d1VetD2Rook = team.driver1.isVeteran() && team.driver2.isRookieOrJunior();
    bool d2VetD1Rook = team.driver2.isVeteran() && team.driver1.isRookieOrJunior();
    return d1VetD2Rook || d2VetD1Rook;
}

// Veteran + Rookie synergy: boosts setup data & cushions rookie CONS mistakes
inline double getMentorshipSetupBonus(const TeamData& team) {
    if (!hasVeteranRookiePairing(team)) {
        return 0.0;
    }
    const DriverStats& vet = team.driver1.isVeteran() ? team.driver1 : team.driver2;
    return 0.5 + std::max(0, vet.effectiveCons() - 80) * 0.03; // ~0.5 to 1.1% weekend setup edge
}

// Run an academy driver in FP1 before Qualifying:
// - Improves rookie/junior growth & LEARN progress
// - Adds setup feedback bonus for the race weekend
// - Costs operational fee + carries small crash/repair risk
inline std::string runFP1Session(TeamData& team, size_t juniorIndex, std::mt19937& rng) {
    if (team.fp1UsedThisRace) {
        return "FP1 slot already used before this race.";
    }
    if (juniorIndex >= team.academy.size()) {
        return "Invalid academy driver selection.";
    }
    constexpr double fp1CostM = 0.45;
    if (team.budgetRemainingM < fp1CostM) {
        return "Not enough Cost Cap budget ($0.45M required) for an FP1 test.";
    }

    DriverStats& jr = team.academy[juniorIndex];
    team.budgetRemainingM -= fp1CostM;
    team.fp1UsedThisRace = true;
    jr.fp1Sessions += 1;

    // Setup data contribution scales with LEARN and COMPOSURE
    double setupGain = 0.35 + (jr.learn + jr.composure) / 400.0;
    team.setupBonus += setupGain;

    // Immediate minor skill growth from track time (capped by POT)
    std::uniform_real_distribution<double> roll(0.0, 1.0);
    double r = roll(rng);
    int statBump = (r < 0.25 + jr.learn / 250.0) ? 1 : 0;
    if (statBump > 0 && !jr.stagnated) {
        if (jr.qual < jr.pot && roll(rng) < 0.5) jr.qual += 1;
        else if (jr.race < jr.pot) jr.race += 1;
        if (jr.cons < jr.pot && roll(rng) < 0.4) jr.cons += 1;
    }

    // Risk of FP1 off-track / crash inversely proportional to COMPOSURE & CONS
    double crashProb = std::clamp(0.14 - (jr.composure + jr.cons) * 0.0006, 0.02, 0.14);
    if (roll(rng) < crashProb) {
        double repairCost = 1.2 + roll(rng) * 1.3;
        if (team.crashReserveM >= repairCost) {
            team.crashReserveM -= repairCost;
        } else {
            double overflow = repairCost - team.crashReserveM;
            team.crashReserveM = 0.0;
            team.budgetRemainingM = std::max(0.0, team.budgetRemainingM - overflow);
        }
        return jr.name + " ran FP1 (+setup " + std::to_string(static_cast<int>(setupGain * 100))
             + "%) but brushed the barrier! Repair cost: $" + formatMillions(repairCost) + "M.";
    }

    return jr.name + " completed a clean FP1! Gained track XP and boosted weekend setup.";
}

// Promote a Junior Academy driver to Seat 1 or Seat 2.
// Applies Rookie Debut CONS nerves, salary savings, and BACKING sponsor boost!
inline std::string promoteJuniorToSeat(TeamData& team, size_t juniorIndex, int seatNumber) {
    if (juniorIndex >= team.academy.size() || (seatNumber != 1 && seatNumber != 2)) {
        return "Invalid promotion target.";
    }

    DriverStats promoted = team.academy[juniorIndex];
    team.academy.erase(team.academy.begin() + static_cast<std::ptrdiff_t>(juniorIndex));

    DriverStats outgoing = (seatNumber == 1) ? team.driver1 : team.driver2;
    promoted.stage = JuniorStage::F1Main;
    promoted.contractYears = 3;
    // Rookie Debut milestone: CONS starts temporarily lower under F1 race pressure
    if (promoted.seasonsInF1 == 0) {
        promoted.rookieNerves = std::clamp(8 - promoted.composure / 20, 2, 7);
    }

    // Cost Cap & Backing impact
    double salarySaved = outgoing.salaryM - promoted.salaryM;
    double backingGain = std::max(0, promoted.backing - outgoing.backing) * 0.06;
    team.budgetRemainingM = std::max(0.0, team.budgetRemainingM + salarySaved + backingGain);

    if (seatNumber == 1) {
        team.driver1 = promoted;
    } else {
        team.driver2 = promoted;
    }

    // Displaced veteran/driver moves to Reserve if younger & academy has room, otherwise enters Free Agency
    if (outgoing.age <= 27 && static_cast<int>(team.academy.size()) < 5) {
        outgoing.stage = JuniorStage::Reserve;
        outgoing.contractYears = 1;
        team.academy.push_back(outgoing);
    } else {
        outgoing.stage = JuniorStage::F1Main;
        outgoing.contractYears = 0;
        freeAgents.push_back(outgoing);
    }

    double netCapDelta = salarySaved + backingGain;
    return "Promoted " + promoted.name + " to Seat #" + std::to_string(seatNumber)
         + " (Rookie nerves: -" + std::to_string(promoted.rookieNerves)
         + " CONS initially; Net Cost Cap change: "
         + (netCapDelta >= 0 ? "+" : "") + formatMillions(netCapDelta) + "M).";
}

// ============================================================
// SCOUTING SYSTEM (TUYEN TRACH VIEN)
// ============================================================
constexpr int MAX_ACADEMY_SIZE = 5;
constexpr int MAX_SCOUT_LEVEL = 5;

inline std::string upgradeScoutNetwork(TeamData& team) {
    if (team.scoutLevel >= MAX_SCOUT_LEVEL) {
        return "Scouting Network is already at maximum Level 5.";
    }
    constexpr double upgradeCostM = 3.0;
    if (team.budgetRemainingM < upgradeCostM) {
        return "Insufficient Cost Cap room ($3.0M required to upgrade Scouting Network).";
    }
    team.budgetRemainingM -= upgradeCostM;
    team.scoutLevel += 1;
    return "Upgraded Scouting Network to Level " + std::to_string(team.scoutLevel)
         + " (higher Wonderkid discovery rate).";
}

inline std::string runScoutingMission(TeamData& team, std::mt19937& rng) {
    if (team.scoutedThisRace) {
        return "Scouts already completed a report before this race.";
    }
    constexpr double missionCostM = 0.5;
    if (team.budgetRemainingM < missionCostM) {
        return "Insufficient Cost Cap room ($0.5M required for scouting mission).";
    }

    team.budgetRemainingM -= missionCostM;
    team.scoutedThisRace = true;
    team.scoutPool.clear();

    static const char* firstInitials[] = {
        "A.", "L.", "M.", "K.", "E.", "S.", "R.", "T.", "N.", "J.", "F.", "C.", "D.", "V."
    };
    static const char* lastNames[] = {
        "Nakamura", "Delacroix", "Lindqvist", "Montoya", "Rossi", "Albers", "Vettel Jr",
        "Moretti", "Kowalski", "Sato", "Bianchi", "Bergman", "Silva", "O'Connor",
        "Takahashi", "De Vries", "Schumacher", "Villeneuve", "Fittipaldi", "Hauger"
    };

    auto nameExists = [&](const std::string& n) {
        if (team.driver1.name == n || team.driver2.name == n) return true;
        for (const auto& a : team.academy) if (a.name == n) return true;
        for (const auto& s : team.scoutPool) if (s.name == n) return true;
        return false;
    };

    std::uniform_real_distribution<double> roll(0.0, 1.0);
    int wonderkidCount = 0;

    for (int k = 0; k < 3; ++k) {
        std::string candName;
        for (int tries = 0; tries < 20; ++tries) {
            int f = static_cast<int>(roll(rng) * 14) % 14;
            int l = static_cast<int>(roll(rng) * 20) % 20;
            candName = std::string(firstInitials[f]) + " " + lastNames[l];
            if (!nameExists(candName)) break;
        }

        // Scout level determines tier & potential ceiling
        double wonderChance = 0.08 + (team.scoutLevel - 1) * 0.11; // Lv1: 8%, Lv5: 52%
        bool isWonderkid = roll(rng) < wonderChance;
        if (isWonderkid) ++wonderkidCount;

        JuniorStage st = JuniorStage::F3;
        int age = 17 + static_cast<int>(roll(rng) * 3); // 17..19
        if (roll(rng) < 0.38) {
            st = JuniorStage::F2;
            age = 19 + static_cast<int>(roll(rng) * 3); // 19..21
        }

        int baseSkill = (st == JuniorStage::F2 ? 75 : 70) + team.scoutLevel + static_cast<int>(roll(rng) * 5);
        int pot = isWonderkid
            ? (91 + static_cast<int>(roll(rng) * 8))   // 91..98
            : (82 + team.scoutLevel + static_cast<int>(roll(rng) * 7)); // 83..93
        pot = std::clamp(pot, 78, 98);

        int q = std::clamp(baseSkill + static_cast<int>(roll(rng) * 3) - 1, 68, pot);
        int r = std::clamp(baseSkill + static_cast<int>(roll(rng) * 3) - 1, 68, pot);
        int c = std::clamp(baseSkill - 2 + static_cast<int>(roll(rng) * 3), 66, pot);
        int lrn = std::clamp((isWonderkid ? 82 : 68) + team.scoutLevel * 2 + static_cast<int>(roll(rng) * 14), 55, 98);
        int cmp = std::clamp(68 + team.scoutLevel * 2 + static_cast<int>(roll(rng) * 16), 60, 94);
        int bck = std::clamp(40 + static_cast<int>(roll(rng) * 48), 30, 92);

        DriverStats jr = makeJunior(candName, age, st, q, r, c, pot, lrn, cmp, bck, st == JuniorStage::F2 ? 0.8 : 0.5);
        if (isWonderkid && pot >= 94) {
            jr.trajectory = CareerTrajectory::Breakout;
        }
        team.scoutPool.push_back(std::move(jr));
    }

    return "Scouts (Lv." + std::to_string(team.scoutLevel) + ") returned with 3 prospects"
         + (wonderkidCount > 0 ? " (" + std::to_string(wonderkidCount) + " Wonderkid!)" : ".");
}

inline std::string signScoutedProspect(TeamData& team, size_t scoutIdx) {
    if (scoutIdx >= team.scoutPool.size()) {
        return "Invalid scouted prospect selection.";
    }
    if (static_cast<int>(team.academy.size()) >= MAX_ACADEMY_SIZE) {
        return "Junior Academy is full (max " + std::to_string(MAX_ACADEMY_SIZE) + " prospects). Release someone first.";
    }

    DriverStats prospect = team.scoutPool[scoutIdx];
    double feeM = calcScoutingFeeM(prospect);
    if (team.budgetRemainingM < feeM) {
        return "Insufficient Cost Cap room ($" + formatMillions(feeM) + "M signing fee required).";
    }

    team.budgetRemainingM -= feeM;
    team.scoutPool.erase(team.scoutPool.begin() + static_cast<std::ptrdiff_t>(scoutIdx));
    team.academy.push_back(prospect);
    return "Signed " + prospect.name + " (" + stageToString(prospect.stage) + ", POT "
         + std::to_string(prospect.pot) + ") to Junior Academy for $" + formatMillions(feeM) + "M.";
}

inline std::string releaseAcademyJunior(TeamData& team, size_t juniorIndex) {
    if (juniorIndex >= team.academy.size()) {
        return "Invalid academy driver selection.";
    }
    std::string name = team.academy[juniorIndex].name;
    team.academy.erase(team.academy.begin() + static_cast<std::ptrdiff_t>(juniorIndex));
    return "Released " + name + " from the Junior Academy.";
}

// End-of-season progression:
// - Junior Academy & young F1 drivers grow via LEARN, races, FP1s, with Bust vs Breakout risk
// - Older drivers preserve/gain CONS while QUAL slowly declines past age 34
inline std::vector<std::string> processEndOfSeasonDrivers(TeamData& team, std::mt19937& rng) {
    std::vector<std::string> notes;
    std::uniform_real_distribution<double> roll(0.0, 1.0);

    auto updateDriver = [&](DriverStats& d, bool isMainSeat) {
        d.age += 1;
        if (isMainSeat) {
            d.seasonsInF1 += 1;
            d.racesDriven += NUM_MAIN_RACES;
            // Debut nerves clear as experience builds
            d.rookieNerves = std::max(0, d.rookieNerves - 4);
        }

        if (d.age <= 25 && !d.stagnated) {
            // Bust vs. Breakout roll for high-potential young drivers
            if (d.trajectory == CareerTrajectory::Normal && d.seasonsInF1 <= 2) {
                double pressurePenalty = (100 - d.composure) * 0.002;
                double bustChance = std::clamp(0.14 + pressurePenalty - (team.inf - 75) * 0.002, 0.05, 0.25);
                double breakoutChance = std::clamp(0.15 + (d.learn - 70) * 0.004, 0.08, 0.35);

                double r = roll(rng);
                if (r < bustChance) {
                    d.trajectory = CareerTrajectory::Bust;
                    d.stagnated = true;
                    d.pot = std::min(d.pot, std::max({d.qual, d.race, d.cons}) + 2);
                    notes.push_back(d.name + " hit a plateau (Bust): struggled with pressure/car philosophy.");
                    return;
                } else if (r > 1.0 - breakoutChance) {
                    d.trajectory = CareerTrajectory::Breakout;
                    notes.push_back(d.name + " had a BREAKOUT year! Rapid development toward POT " + std::to_string(d.pot) + ".");
                }
            }

            // Growth calculation based on LEARN, stage exposure, FP1s, and team INF
            double stageFactor = isMainSeat ? 1.35 : (d.stage == JuniorStage::F2 ? 1.0 : (d.stage == JuniorStage::Reserve ? 0.75 + d.fp1Sessions * 0.15 : 0.85));
            double infFactor = 0.85 + (team.inf - 75) * 0.01;
            double mult = (d.trajectory == CareerTrajectory::Breakout) ? 1.45 : 1.0;

            int maxGain = static_cast<int>(std::round((d.learn / 24.0) * stageFactor * infFactor * mult));
            maxGain = std::clamp(maxGain, 0, 5);

            if (!isMainSeat && d.fp1Sessions == 0 && d.stage == JuniorStage::Reserve) {
                maxGain = std::max(0, maxGain - 1); // Slower growth if left idle without FP1
            }

            if (maxGain > 0) {
                d.qual = std::min(d.pot, d.qual + (maxGain + 1) / 2);
                d.race = std::min(d.pot, d.race + (maxGain + 1) / 2);
                d.cons = std::min(d.pot, d.cons + maxGain / 2);
                d.composure = std::min(98, d.composure + 1 + (isMainSeat ? 1 : 0));
            }
            d.fp1Sessions = 0;

            // Advance F3 -> F2 -> Reserve automatically when ready
            if (!isMainSeat) {
                if (d.stage == JuniorStage::F3 && d.age >= 20) d.stage = JuniorStage::F2;
                else if (d.stage == JuniorStage::F2 && d.age >= 22) d.stage = JuniorStage::Reserve;
            }
        } else if (d.age >= 35) {
            // Aging curve: reflexes (QUAL) gradually decline; racecraft/CONS hold or rise slightly
            int qualDrop = (d.age >= 40) ? 2 : 1;
            if (roll(rng) < 0.75) {
                d.qual = std::max(65, d.qual - qualDrop);
            }
            if (d.age <= 38 && roll(rng) < 0.35) {
                d.cons = std::min(99, d.cons + 1);
            } else if (d.age >= 41 && roll(rng) < 0.45) {
                d.race = std::max(68, d.race - 1);
            }
        }
    };

    updateDriver(team.driver1, true);
    updateDriver(team.driver2, true);
    for (auto& jr : team.academy) {
        updateDriver(jr, false);
    }

    // Retire / release over-aged or stagnated Academy juniors
    for (size_t i = team.academy.size(); i > 0; --i) {
        const auto& jr = team.academy[i - 1];
        if (jr.age >= 28 || (jr.stagnated && jr.age >= 25)) {
            notes.push_back(jr.name + " left the Junior Academy at age " + std::to_string(jr.age) + ".");
            team.academy.erase(team.academy.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }

    // Main seat Driver Retirement check & automatic replacement
    auto handleMainRetirement = [&](int seatNum) {
        DriverStats& seatDrv = (seatNum == 1) ? team.driver1 : team.driver2;
        int retirePct = getRetirementRiskPct(seatDrv.age);
        if (retirePct <= 0) return;

        if (roll(rng) * 100.0 < static_cast<double>(retirePct)) {
            std::string retiredName = seatDrv.name;
            int retiredAge = seatDrv.age;
            int retiredSeasons = seatDrv.seasonsInF1;

            if (!team.academy.empty()) {
                // Pick best ready academy prospect (stage priority + current skill + POT)
                size_t bestIdx = 0;
                double bestScore = -1.0;
                for (size_t i = 0; i < team.academy.size(); ++i) {
                    const auto& c = team.academy[i];
                    double stBonus = (c.stage == JuniorStage::Reserve) ? 8.0 : (c.stage == JuniorStage::F2 ? 4.0 : 0.0);
                    double sc = stBonus + 0.65 * calcDriverIndividual(c) + 0.35 * c.pot;
                    if (sc > bestScore) {
                        bestScore = sc;
                        bestIdx = i;
                    }
                }
                DriverStats replacement = team.academy[bestIdx];
                team.academy.erase(team.academy.begin() + static_cast<std::ptrdiff_t>(bestIdx));
                replacement.stage = JuniorStage::F1Main;
                replacement.contractYears = 2;
                if (replacement.seasonsInF1 == 0) {
                    replacement.rookieNerves = std::clamp(8 - replacement.composure / 20, 2, 7);
                }
                seatDrv = replacement;
                notes.push_back(retiredName + " RETIRED at age " + std::to_string(retiredAge)
                                + " (" + std::to_string(retiredSeasons) + " F1 seasons)! Promoted "
                                + replacement.name + " to Seat #" + std::to_string(seatNum) + ".");
            } else if (!freeAgents.empty()) {
                size_t bestFa = 0;
                double bestOvr = -1.0;
                for (size_t i = 0; i < freeAgents.size(); ++i) {
                    double ovr = calcDriverIndividual(freeAgents[i]);
                    if (ovr > bestOvr) { bestOvr = ovr; bestFa = i; }
                }
                DriverStats fa = freeAgents[bestFa];
                freeAgents.erase(freeAgents.begin() + static_cast<std::ptrdiff_t>(bestFa));
                fa.stage = JuniorStage::F1Main;
                fa.contractYears = 2;
                seatDrv = fa;
                notes.push_back(retiredName + " RETIRED at age " + std::to_string(retiredAge)
                                + "! Signed free agent " + fa.name + " to Seat #" + std::to_string(seatNum) + ".");
            } else {
                // Fallback: sign a free-agent driver so team always has 2 cars
                static const char* freeAgentsPool[] = {"F. Vesti", "L. Sargeant", "V. Martins", "Z. Zhou", "K. Magnussen", "F. Drugovich"};
                int idx = static_cast<int>(roll(rng) * 6) % 6;
                DriverStats fa = makeMainDriver(freeAgentsPool[idx], 24, 78, 79, 78, 84, 55, 78, 60, 3.0, 1);
                fa.contractYears = 2;
                seatDrv = fa;
                notes.push_back(retiredName + " RETIRED at age " + std::to_string(retiredAge)
                                + "! Signed free agent " + fa.name + " to Seat #" + std::to_string(seatNum) + ".");
            }
        }
    };

    handleMainRetirement(1);
    handleMainRetirement(2);

    // Refresh scouting shortlist at end of season
    team.scoutPool.clear();

    // Keep academy fresh if prospects age out or get promoted
    if (team.academy.size() < 2) {
        static const char* prospectPool[] = {"K. Nakamura", "E. Delacroix", "M. Lindqvist", "S. Montoya", "L. Rossi", "J. Albers"};
        std::string chosenName = prospectPool[static_cast<int>(roll(rng) * 6) % 6];
        for (int tries = 0; tries < 6; ++tries) {
            std::string cand = prospectPool[static_cast<int>(roll(rng) * 6) % 6];
            bool dup = (team.driver1.name == cand || team.driver2.name == cand);
            for (const auto& a : team.academy) if (a.name == cand) dup = true;
            if (!dup) { chosenName = cand; break; }
        }
        int base = 71 + static_cast<int>(roll(rng) * 6);
        int pot = 85 + static_cast<int>(roll(rng) * 12);
        int lrn = 75 + static_cast<int>(roll(rng) * 20);
        int cmp = 70 + static_cast<int>(roll(rng) * 18);
        int bck = 45 + static_cast<int>(roll(rng) * 40);
        team.academy.push_back(makeJunior(chosenName, 18, JuniorStage::F3, base, base, base - 2, pot, lrn, cmp, bck, 0.5));
    }

    return notes;
}

