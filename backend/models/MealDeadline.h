#ifndef MEAL_DEADLINE_H
#define MEAL_DEADLINE_H

#include <ctime>
#include <iostream>
#include <string>
#include "models/MessMenuEntry.h"
#include "storage/CsvUtils.h"

// Configures opt-out cutoff and service time for Breakfast, Lunch, or Dinner.
// Cutoff is expressed relative to the meal date in Asia/Kolkata local time (e.g., dayOffset = -1 for previous evening).
class MealDeadline {
private:
    std::string meal;
    std::string cutoffTime;  // "HH:MM"
    int dayOffset;           // e.g., -1 (previous day) or 0 (same day)
    std::string serviceTime; // "HH:MM" on the meal date
    int cutoffHour;
    int cutoffMinute;
    int serviceHour;
    int serviceMinute;
    bool valid;

public:
    MealDeadline()
        : dayOffset(0), cutoffHour(0), cutoffMinute(0), serviceHour(0), serviceMinute(0), valid(false) {}

    MealDeadline(const std::string& meal,
                 const std::string& cutoffTime,
                 int dayOffset,
                 const std::string& serviceTime) {
        this->valid = false;
        this->dayOffset = dayOffset;
        if (!MessMenuEntry::isValidMeal(meal)) {
            return;
        }
        int cH = 0, cM = 0, sH = 0, sM = 0;
        if (!CsvUtils::parseTimeHHMM(cutoffTime, cH, cM) ||
            !CsvUtils::parseTimeHHMM(serviceTime, sH, sM)) {
            return;
        }
        if (dayOffset != -1 && dayOffset != 0) {
            return;
        }
        const int cutoffOffsetMins = dayOffset * 1440 + (cH * 60 + cM);
        const int serviceOffsetMins = sH * 60 + sM;
        // Cutoff must strictly precede meal service time
        if (cutoffOffsetMins >= serviceOffsetMins) {
            return;
        }

        this->meal = meal;
        this->cutoffTime = cutoffTime;
        this->serviceTime = serviceTime;
        this->cutoffHour = cH;
        this->cutoffMinute = cM;
        this->serviceHour = sH;
        this->serviceMinute = sM;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getMeal() const { return meal; }
    std::string getCutoffTime() const { return cutoffTime; }
    int getDayOffset() const { return dayOffset; }
    std::string getServiceTime() const { return serviceTime; }

    bool computeCutoffUtc(const std::string& mealDate, int tzOffsetSeconds, std::time_t& outUtc) const {
        if (!valid) return false;
        return CsvUtils::localDateTimeToUtc(mealDate, dayOffset, cutoffHour, cutoffMinute, tzOffsetSeconds, outUtc);
    }

    bool computeServiceUtc(const std::string& mealDate, int tzOffsetSeconds, std::time_t& outUtc) const {
        if (!valid) return false;
        return CsvUtils::localDateTimeToUtc(mealDate, 0, serviceHour, serviceMinute, tzOffsetSeconds, outUtc);
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid meal deadline config.\n";
            return;
        }
        std::cout << meal << " | Cutoff: " << cutoffTime
                  << " (dayOffset " << dayOffset << ")"
                  << " | Service: " << serviceTime << "\n";
    }
};

#endif
