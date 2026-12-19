#ifndef MEAL_COUNT_RECORD_H
#define MEAL_COUNT_RECORD_H

#include <ctime>
#include <iostream>
#include <string>
#include "models/MessMenuEntry.h"
#include "storage/CsvUtils.h"
#include "utils/DisplayFormat.h"

// Represents an immutable finalized headcount record locked once a meal's cutoff timestamp has passed
class MealCountRecord {
private:
    std::string mealDate; // YYYY-MM-DD
    std::string meal;     // Breakfast, Lunch, Dinner
    int finalCount;
    std::time_t cutoffAt;
    std::time_t finalisedAt;
    bool valid;

public:
    static std::string makeKey(const std::string& mealDate, const std::string& meal) {
        return mealDate + "|" + meal;
    }

    MealCountRecord() : finalCount(0), cutoffAt(0), finalisedAt(0), valid(false) {}

    MealCountRecord(const std::string& mealDate,
                    const std::string& meal,
                    int finalCount,
                    std::time_t cutoffAt,
                    std::time_t finalisedAt) {
        if (!CsvUtils::isValidDateString(mealDate) || !MessMenuEntry::isValidMeal(meal) ||
            finalCount < 0 || cutoffAt <= 0 || finalisedAt < cutoffAt) {
            this->finalCount = 0;
            this->cutoffAt = 0;
            this->finalisedAt = 0;
            this->valid = false;
            return;
        }
        this->mealDate = mealDate;
        this->meal = meal;
        this->finalCount = finalCount;
        this->cutoffAt = cutoffAt;
        this->finalisedAt = finalisedAt;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getMealDate() const { return mealDate; }
    std::string getMeal() const { return meal; }
    int getFinalCount() const { return finalCount; }
    std::time_t getCutoffAt() const { return cutoffAt; }
    std::time_t getFinalisedAt() const { return finalisedAt; }
    std::string getKey() const { return makeKey(mealDate, meal); }

    void display() const {
        if (!valid) {
            std::cout << "Invalid finalized meal count record.\n";
            return;
        }
        std::cout << DisplayFormat::formatIsoDateToDisplay(mealDate) << " | " << meal
                  << " | Final Count: " << finalCount
                  << " | Cutoff(IST): " << DisplayFormat::formatDateTimeIST(cutoffAt)
                  << " | Finalised(IST): " << DisplayFormat::formatDateTimeIST(finalisedAt) << "\n";
    }
};

#endif
