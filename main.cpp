#include <iostream>
#include <string>
#include "GameManager.h"

#include "Console.h"

int main() {
    Console::init(180, 150, "Yu-Gi-Oh! OCG - Master Rule 5");

    std::cout << "Welcome to Yu-Gi-Oh! OCG Console Simulator (Master Rule 5)\n";
    std::cout << "Starting game...\n";

    GameManager game("Player 1", "Player 2");
    if (!game.setupGame()) {
        std::cout << "\nCould not start the duel. Press Enter to exit...";
        std::string dummy;
        std::getline(std::cin, dummy);
        return 1;
    }
    game.startGameLoop();

    std::cout << "\nPress Enter to exit...";
    std::string dummy;
    std::getline(std::cin, dummy);
    return 0;
}
