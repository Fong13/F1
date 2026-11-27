#pragma once

#include "Academy.h"
#include "Data.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

inline double calcDriverMarketValueM(const DriverStats& d) {
    double ovr = calcDriverIndividual(d);
    double ageFactor = (d.age <= 26) ? 1.25 : (d.age >= 35 ? 0.65 : 1.0);
    double potBonus = std::max(0, d.pot - 84) * 0.65;
    double raw = (std::max(0.0, ovr - 70.0) * 0.85 + potBonus) * ageFactor + d.backing * 0.04;
    return std::clamp(std::round(raw * 10.0) / 10.0, 1.0, 48.0);
}

inline double calcContractBuyoutM(const DriverStats& d) {
    if (d.contractYears <= 0) return 0.5; // Expiring contract: minimal compensation
    double raw = d.salaryM * static_cast<double>(d.contractYears) * 0.55 + calcDriverMarketValueM(d) * 0.35;
    return std::clamp(std::round(raw * 10.0) / 10.0, 1.5, 55.0);
}

inline double calcFreeAgentSignFeeM(const DriverStats& d) {
    double ovr = calcDriverIndividual(d);
    double raw = 0.5 + std::max(0.0, ovr - 74.0) * 0.18 + std::max(0, d.pot - 84) * 0.12;
    return std::clamp(std::round(raw * 10.0) / 10.0, 0.5, 5.5);
}

inline double calcRenewalFeeM(const DriverStats& d) {
    double raw = 0.6 + d.salaryM * 0.12;
    return std::clamp(std::round(raw * 10.0) / 10.0, 0.6, 6.0);
}

inline int calcTransferInterestPct(
    const TeamData& buyer,
    const TeamData& seller,
    const DriverStats& target,
    bool salaryBoost
) {
    int buyerOvr = calculateTeamOVR(buyer).ovr;
    int sellerOvr = calculateTeamOVR(seller).ovr;
    int diff = buyerOvr - sellerOvr;

    // Base willingness scales with team prestige difference and remaining contract
    int interest = 62 + diff * 3 - target.contractYears * 8;
    if (target.contractYears <= 0) interest += 18;
    if (salaryBoost) interest += 22;

    // Very top drivers (OVR >= 91) hesitate to drop to backmarkers unless heavily compensated
    double drvOvr = calcDriverIndividual(target);
    if (drvOvr >= 91.0 && buyerOvr < 84) {
        interest -= 20;
    }

    return std::clamp(interest, 10, 98);
}

inline void displaceDriverFromSeat(TeamData& team, DriverStats outgoing) {
    outgoing.rookieNerves = 0;
    if (outgoing.age <= 27 && static_cast<int>(team.academy.size()) < MAX_ACADEMY_SIZE) {
        outgoing.stage = JuniorStage::Reserve;
        outgoing.contractYears = 1;
        team.academy.push_back(std::move(outgoing));
    } else if (getRetirementRiskPct(outgoing.age) < 90) {
        outgoing.stage = JuniorStage::F1Main;
        outgoing.contractYears = 0;
        freeAgents.push_back(std::move(outgoing));
    }
}

inline std::string renewDriverContract(TeamData& team, int seatNumber, int addYears) {
    if ((seatNumber != 1 && seatNumber != 2) || addYears <= 0) {
        return "Invalid contract renewal target.";
    }
    DriverStats& drv = (seatNumber == 1) ? team.driver1 : team.driver2;
    double feeM = calcRenewalFeeM(drv);
    if (team.budgetRemainingM < feeM) {
        return "Insufficient Cost Cap room ($" + formatMillions(feeM) + "M renewal bonus needed).";
    }

    team.budgetRemainingM -= feeM;
    double drvOvr = calcDriverIndividual(drv);
    double targetSalary = std::clamp(std::round(((drvOvr - 72.0) * 1.15) * 10.0) / 10.0, 1.5, 42.0);
    // Slight adjustment toward market salary, capped gently
    double oldSalary = drv.salaryM;
    drv.salaryM = std::clamp(std::round(((oldSalary * 0.7 + targetSalary * 0.3)) * 10.0) / 10.0, 1.5, 45.0);
    drv.contractYears = std::min(5, drv.contractYears + addYears);

    return "Renewed " + drv.name + " (Seat #" + std::to_string(seatNumber) + ") for +"
         + std::to_string(addYears) + " yrs (now " + std::to_string(drv.contractYears)
         + " yrs, salary $" + formatMillions(drv.salaryM) + "M, bonus $" + formatMillions(feeM) + "M).";
}

inline std::string signFreeAgentToSeat(
    TeamData& player,
    size_t faIdx,
    int seatNumber,
    int contractYears,
    bool salaryBoost
) {
    if (faIdx >= freeAgents.size() || (seatNumber != 1 && seatNumber != 2)) {
        return "Invalid free agent signing selection.";
    }

    DriverStats incoming = freeAgents[faIdx];
    double feeM = calcFreeAgentSignFeeM(incoming) + (salaryBoost ? 1.0 : 0.0);
    double newSalary = std::round((incoming.salaryM * (salaryBoost ? 1.15 : 1.0)) * 10.0) / 10.0;
    DriverStats& seatRef = (seatNumber == 1) ? player.driver1 : player.driver2;

    double salaryDelta = std::max(0.0, newSalary - seatRef.salaryM);
    double totalUpfront = feeM + salaryDelta * 0.5;

    if (player.budgetRemainingM < totalUpfront) {
        return "Insufficient Cost Cap room ($" + formatMillions(totalUpfront) + "M needed to sign " + incoming.name + ").";
    }

    player.budgetRemainingM -= totalUpfront;
    freeAgents.erase(freeAgents.begin() + static_cast<std::ptrdiff_t>(faIdx));

    DriverStats outgoing = seatRef;
    incoming.stage = JuniorStage::F1Main;
    incoming.salaryM = newSalary;
    incoming.contractYears = std::clamp(contractYears, 1, 4);
    if (incoming.seasonsInF1 == 0 && incoming.rookieNerves == 0) {
        incoming.rookieNerves = std::clamp(6 - incoming.composure / 22, 1, 5);
    }

    seatRef = incoming;
    if (seatNumber == 1) player.driver1Points = 0;
    else player.driver2Points = 0;

    displaceDriverFromSeat(player, std::move(outgoing));

    return "Signed Free Agent " + incoming.name + " to Seat #" + std::to_string(seatNumber)
         + " (" + std::to_string(incoming.contractYears) + "Y, $" + formatMillions(incoming.salaryM)
         + "M/yr; Cost Cap -$" + formatMillions(totalUpfront) + "M).";
}

inline std::string poachRivalDriver(
    std::vector<TeamData>& allTeams,
    size_t buyerIdx,
    size_t sellerIdx,
    int sellerSeat,
    int buyerSeat,
    int contractYears,
    bool salaryBoost,
    std::mt19937& rng
) {
    if (buyerIdx >= allTeams.size() || sellerIdx >= allTeams.size() || buyerIdx == sellerIdx) {
        return "Invalid transfer target.";
    }
    if ((sellerSeat != 1 && sellerSeat != 2) || (buyerSeat != 1 && buyerSeat != 2)) {
        return "Invalid seat selection.";
    }

    TeamData& buyer = allTeams[buyerIdx];
    TeamData& seller = allTeams[sellerIdx];
    DriverStats& targetRef = (sellerSeat == 1) ? seller.driver1 : seller.driver2;
    DriverStats& buyerSeatRef = (buyerSeat == 1) ? buyer.driver1 : buyer.driver2;

    double buyoutM = calcContractBuyoutM(targetRef);
    double newSalary = std::round((targetRef.salaryM * (salaryBoost ? 1.20 : 1.05)) * 10.0) / 10.0;
    double salaryDelta = std::max(0.0, newSalary - buyerSeatRef.salaryM);
    double totalCost = buyoutM + salaryDelta * 0.5;

    if (buyer.budgetRemainingM < totalCost) {
        return "Insufficient Cost Cap room ($" + formatMillions(totalCost) + "M buyout + cap adjustment needed).";
    }

    int interest = calcTransferInterestPct(buyer, seller, targetRef, salaryBoost);
    std::uniform_real_distribution<double> roll(0.0, 100.0);
    if (roll(rng) >= static_cast<double>(interest)) {
        // Failed negotiation costs minor legal/agent fee
        buyer.budgetRemainingM = std::max(0.0, buyer.budgetRemainingM - 0.3);
        return targetRef.name + " REJECTED transfer talks (" + std::to_string(interest)
             + "% interest)! Agent fee -$0.3M. Try Salary Boost or raise Team OVR.";
    }

    // Complete transfer!
    buyer.budgetRemainingM -= totalCost;
    seller.budgetRemainingM = std::min(125.0, seller.budgetRemainingM + buyoutM * 0.70);

    DriverStats incoming = targetRef;
    DriverStats buyerOutgoing = buyerSeatRef;

    incoming.salaryM = newSalary;
    incoming.contractYears = std::clamp(contractYears, 1, 4);
    incoming.stage = JuniorStage::F1Main;
    buyerSeatRef = incoming;
    if (buyerSeat == 1) buyer.driver1Points = 0;
    else buyer.driver2Points = 0;

    displaceDriverFromSeat(buyer, std::move(buyerOutgoing));

    // Seller fills vacated seat from Academy or Free Agents
    if (!seller.academy.empty()) {
        size_t bestIdx = 0;
        double bestSc = -1.0;
        for (size_t i = 0; i < seller.academy.size(); ++i) {
            double sc = calcDriverIndividual(seller.academy[i]) * 0.6 + seller.academy[i].pot * 0.4;
            if (sc > bestSc) { bestSc = sc; bestIdx = i; }
        }
        DriverStats rep = seller.academy[bestIdx];
        seller.academy.erase(seller.academy.begin() + static_cast<std::ptrdiff_t>(bestIdx));
        rep.stage = JuniorStage::F1Main;
        rep.contractYears = 2;
        if (rep.seasonsInF1 == 0) rep.rookieNerves = std::clamp(8 - rep.composure / 20, 2, 7);
        targetRef = rep;
    } else if (!freeAgents.empty()) {
        size_t bestFa = 0;
        double bestOvr = -1.0;
        for (size_t i = 0; i < freeAgents.size(); ++i) {
            double ovr = calcDriverIndividual(freeAgents[i]);
            if (ovr > bestOvr) { bestOvr = ovr; bestFa = i; }
        }
        DriverStats rep = freeAgents[bestFa];
        freeAgents.erase(freeAgents.begin() + static_cast<std::ptrdiff_t>(bestFa));
        rep.stage = JuniorStage::F1Main;
        rep.contractYears = 2;
        targetRef = rep;
    } else {
        targetRef = makeMainDriver("K. Kobayashi", 26, 75, 76, 76, 82, 50, 78, 60, 2.0, 1);
    }

    if (sellerSeat == 1) seller.driver1Points = 0;
    else seller.driver2Points = 0;

    return "BLOCKBUSTER TRANSFER! Signed " + incoming.name + " from " + seller.name
         + " to Seat #" + std::to_string(buyerSeat) + " for $" + formatMillions(buyoutM)
         + "M buyout (" + std::to_string(incoming.contractYears) + "Y). "
         + seller.name + " promoted/signed " + targetRef.name + ".";
}

// ============================================================
// END-OF-SEASON SILLY SEASON (CONTRACTS & AI TRANSFERS)
// ============================================================
inline std::vector<std::string> runEndOfSeasonTransferMarket(
    std::vector<TeamData>& allTeams,
    std::mt19937& rng
) {
    std::vector<std::string> notes;
    std::uniform_real_distribution<double> roll(0.0, 1.0);

    // 1. Age & retire free agents
    for (size_t i = freeAgents.size(); i > 0; --i) {
        auto& fa = freeAgents[i - 1];
        fa.age += 1;
        if (fa.age >= 35) {
            fa.qual = std::max(64, fa.qual - 1);
        }
        int rPct = getRetirementRiskPct(fa.age);
        if ((rPct > 0 && roll(rng) * 100.0 < static_cast<double>(rPct)) || (fa.age >= 34 && calcDriverIndividual(fa) < 74.0)) {
            notes.push_back("Free Agent " + fa.name + " retired from motorsport (age " + std::to_string(fa.age) + ").");
            freeAgents.erase(freeAgents.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }

    // 2. Tick contract years down for all main seats; handle expiring contracts
    for (size_t ti = 0; ti < allTeams.size(); ++ti) {
        TeamData& t = allTeams[ti];
        for (int seat = 1; seat <= 2; ++seat) {
            DriverStats& d = (seat == 1) ? t.driver1 : t.driver2;
            if (d.contractYears > 0) {
                d.contractYears -= 1;
            }
            if (d.contractYears <= 0) {
                double teamAvgDrv = calculateTeamOVR(t).drv;
                double dOvr = calcDriverIndividual(d);

                // Team decides whether to renew or enter Silly Season
                bool teamWantsKeep = (dOvr >= teamAvgDrv - 3.5) && (roll(rng) < 0.65);
                if (teamWantsKeep) {
                    d.contractYears = 1 + (static_cast<int>(roll(rng) * 2.0) % 2);
                    // Only log notable renewals for big names or expiring seats
                    if (dOvr >= 88.0) {
                        notes.push_back(t.name + " extended " + d.name + "'s contract (" + std::to_string(d.contractYears) + "Y).");
                    }
                } else {
                    // Seat opens up -> outgoing enters Free Agency, team picks upgrade from FA or Academy
                    std::string oldName = d.name;
                    DriverStats outgoing = d;
                    outgoing.contractYears = 0;

                    // Pick best candidate from Academy or Free Agents
                    double bestFaOvr = -1.0;
                    size_t bestFaIdx = 0;
                    for (size_t k = 0; k < freeAgents.size(); ++k) {
                        double o = calcDriverIndividual(freeAgents[k]);
                        if (o > bestFaOvr) { bestFaOvr = o; bestFaIdx = k; }
                    }

                    double bestAcScore = -1.0;
                    size_t bestAcIdx = 0;
                    for (size_t k = 0; k < t.academy.size(); ++k) {
                        double sc = calcDriverIndividual(t.academy[k]) + (t.academy[k].pot - 82) * 0.45;
                        if (sc > bestAcScore) { bestAcScore = sc; bestAcIdx = k; }
                    }

                    if (!t.academy.empty() && (bestAcScore >= bestFaOvr - 1.5 || freeAgents.empty())) {
                        DriverStats rep = t.academy[bestAcIdx];
                        t.academy.erase(t.academy.begin() + static_cast<std::ptrdiff_t>(bestAcIdx));
                        rep.stage = JuniorStage::F1Main;
                        rep.contractYears = 2;
                        if (rep.seasonsInF1 == 0) rep.rookieNerves = std::clamp(8 - rep.composure / 20, 2, 7);
                        d = rep;
                        freeAgents.push_back(std::move(outgoing));
                        notes.push_back("[Silly Season] " + t.name + " signed academy prospect " + d.name
                                        + " to replace " + oldName + ".");
                    } else if (!freeAgents.empty() && bestFaOvr >= dOvr - 2.0) {
                        DriverStats rep = freeAgents[bestFaIdx];
                        freeAgents.erase(freeAgents.begin() + static_cast<std::ptrdiff_t>(bestFaIdx));
                        rep.stage = JuniorStage::F1Main;
                        rep.contractYears = 2;
                        d = rep;
                        freeAgents.push_back(std::move(outgoing));
                        notes.push_back("[Silly Season] " + t.name + " signed Free Agent " + d.name
                                        + " (replacing " + oldName + ").");
                    } else {
                        d.contractYears = 1; // Re-signed on 1-year stopgap deal
                    }
                }
            }
        }
    }

    // Keep Free Agent pool healthy if it gets too small
    if (freeAgents.size() < 5) {
        static const char* extraNames[] = {"C. Ilott", "L. Deletraz", "R. Shwartzman", "F. Hauger", "A. Leclerc", "G. Saucy"};
        for (int tries = 0; tries < 6 && freeAgents.size() < 6; ++tries) {
            std::string nm = extraNames[static_cast<int>(roll(rng) * 6) % 6];
            bool dup = false;
            for (const auto& t : allTeams) {
                if (t.driver1.name == nm || t.driver2.name == nm) dup = true;
            }
            for (const auto& fa : freeAgents) {
                if (fa.name == nm) dup = true;
            }
            if (!dup) {
                int base = 75 + static_cast<int>(roll(rng) * 6);
                DriverStats fa = makeMainDriver(nm, 24, base, base, base - 1, base + 6, 55, 78, 60, 2.0, 1);
                fa.contractYears = 0;
                freeAgents.push_back(std::move(fa));
            }
        }
    }

    return notes;
}
