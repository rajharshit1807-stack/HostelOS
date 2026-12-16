#ifndef MEAL_PREFERENCE_H
#define MEAL_PREFERENCE_H

#include <cctype>
#include <ctime>
#include <string>
#include "models/MessMenuEntry.h"
#include "storage/CsvUtils.h"

// Represents a student's meal preference (attending vs opted-out) for a specific date and meal
class MealPreference {
private:
    std::string studentId;
    std::string mealDate; // YYYY-MM-DD (local hostel date)
    std::string meal;     // Breakfast, Lunch, Dinner
    bool attending;
    std::time_t updatedAt;
    bool valid;

    static bool isBlank(const std::string& text) {
        for (char ch : text) {
            if (!std::isspace(static_cast<unsigned char>(ch))) {
                return false;
            }
        }
        return true;
    }

public:
    static std::string makeKey(const std::string& studentId,
                               const std::string& mealDate,
                               const std::string& meal) {
        return studentId + "|" + mealDate + "|" + meal;
    }

    MealPreference() : attending(true), updatedAt(0), valid(false) {}

    MealPreference(const std::string& studentId,
                   const std::string& mealDate,
                   const std::string& meal,
                   bool attending,
                   std::time_t updatedAt) {
        if (isBlank(studentId) || !CsvUtils::isValidDateString(mealDate) ||
            !MessMenuEntry::isValidMeal(meal) || updatedAt <= 0) {
            this->attending = true;
            this->updatedAt = 0;
            this->valid = false;
            return;
        }
        this->studentId = studentId;
        this->mealDate = mealDate;
        this->meal = meal;
        this->attending = attending;
        this->updatedAt = updatedAt;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getStudentId() const { return studentId; }
    std::string getMealDate() const { return mealDate; }
    std::string getMeal() const { return meal; }
    bool isAttending() const { return attending; }
    std::time_t getUpdatedAt() const { return updatedAt; }
    std::string getKey() const { return makeKey(studentId, mealDate, meal); }

    bool updateAttending(bool newAttending, std::time_t timestamp) {
        if (!valid || timestamp < updatedAt) {
            return false;
        }
        attending = newAttending;
        updatedAt = timestamp;
        return true;
    }
};

#endif
