#ifndef MESS_MENU_ENTRY_H
#define MESS_MENU_ENTRY_H

#include <cctype>
#include <iostream>
#include <string>
#include <vector>

// Represents a single weekly meal menu slot (e.g., Monday Breakfast)
class MessMenuEntry {
private:
    std::string weekday;
    std::string meal;
    std::string menuText;
    bool enabled;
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
    static const std::vector<std::string>& validWeekdays() {
        static const std::vector<std::string> days = {
            "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
        };
        return days;
    }

    static const std::vector<std::string>& validMeals() {
        static const std::vector<std::string> meals = {
            "Breakfast", "Lunch", "Dinner"
        };
        return meals;
    }

    static bool isValidWeekday(const std::string& day) {
        for (const auto& d : validWeekdays()) {
            if (d == day) return true;
        }
        return false;
    }

    static bool isValidMeal(const std::string& m) {
        for (const auto& validM : validMeals()) {
            if (validM == m) return true;
        }
        return false;
    }

    static std::string makeKey(const std::string& day, const std::string& m) {
        return day + "|" + m;
    }

    MessMenuEntry() : enabled(false), valid(false) {}

    MessMenuEntry(const std::string& weekday,
                  const std::string& meal,
                  const std::string& menuText,
                  bool enabled) {
        if (!isValidWeekday(weekday) || !isValidMeal(meal) || isBlank(menuText)) {
            this->enabled = false;
            this->valid = false;
            return;
        }
        this->weekday = weekday;
        this->meal = meal;
        this->menuText = menuText;
        this->enabled = enabled;
        this->valid = true;
    }

    bool isValid() const { return valid; }
    std::string getWeekday() const { return weekday; }
    std::string getMeal() const { return meal; }
    std::string getMenuText() const { return menuText; }
    bool isEnabled() const { return enabled; }
    std::string getKey() const { return makeKey(weekday, meal); }

    bool setMenuText(const std::string& newMenuText) {
        if (!valid || isBlank(newMenuText)) {
            return false;
        }
        menuText = newMenuText;
        return true;
    }

    void setEnabled(bool isEnabledFlag) {
        if (valid) {
            enabled = isEnabledFlag;
        }
    }

    void display() const {
        if (!valid) {
            std::cout << "Invalid mess menu entry.\n";
            return;
        }
        std::cout << weekday << " | " << meal
                  << " | Status: " << (enabled ? "Enabled" : "Disabled")
                  << " | Menu: " << menuText << "\n";
    }
};

#endif
