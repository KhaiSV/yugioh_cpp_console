#include "Player.h"
#include <algorithm>
#include <random>
#include <iostream>

Player::Player(std::string name, int index)
    : name(name), lp(8000), normalSummonsLeft(1), index(index) {}

// Keeps Card::owner / controller / location in sync with the container it is put into.
// Without this every card stayed "owned by player 0, located in the main deck",
// which broke CardMovementManager (cards were never removed from the field on destruction).
void Player::claim(const std::shared_ptr<Card>& card, LocationType loc) {
    if (!card) return;
    if (index >= 0) {
        card->setOwner(index);
        card->setController(index);
        card->setLocation(CardLocation(loc, index));
    } else {
        card->setLocation(CardLocation(loc, card->getOwner()));
    }
}

std::string Player::getName() const { return name; }
int Player::getLP() const { return lp; }
void Player::modifyLP(int amount) { lp += amount; }

bool Player::draw(int count) {
    for (int i = 0; i < count; ++i) {
        if (mainDeck.empty()) {
            std::cout << name << " has no cards left to draw!\n";
            return false;
        }
        auto card = mainDeck.back();
        mainDeck.pop_back();
        claim(card, LocationType::HAND);
        hand.push_back(card);
    }
    return true;
}

void Player::addCardToDeck(std::shared_ptr<Card> card, DeckPlacement placement) {
    if (!card) return;
    claim(card, LocationType::MAIN_DECK);
    if (placement == DeckPlacement::TOP) {
        mainDeck.push_back(card); // top of deck is back()
    } else if (placement == DeckPlacement::BOTTOM) {
        mainDeck.insert(mainDeck.begin(), card); // bottom is front()
    } else {
        mainDeck.push_back(card);
        shuffleDeck();
    }
}

std::shared_ptr<Card> Player::removeTopDeck() {
    if (mainDeck.empty()) return nullptr;
    auto c = mainDeck.back();
    mainDeck.pop_back();
    return c;
}

std::shared_ptr<Card> Player::removeBottomDeck() {
    if (mainDeck.empty()) return nullptr;
    auto c = mainDeck.front();
    mainDeck.erase(mainDeck.begin());
    return c;
}

bool Player::removeCardFromDeck(std::shared_ptr<Card> card) {
    auto it = std::find(mainDeck.begin(), mainDeck.end(), card);
    if (it != mainDeck.end()) {
        mainDeck.erase(it);
        return true;
    }
    return false;
}

void Player::shuffleDeck() {
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(mainDeck.begin(), mainDeck.end(), g);
}

void Player::addCardToExtraDeck(std::shared_ptr<Card> card, bool faceUp) {
    if (!card) return;
    claim(card, faceUp ? LocationType::EXTRA_DECK_FACEUP : LocationType::EXTRA_DECK_FACEDOWN);
    if (faceUp) {
        extraDeckFaceUp.push_back(card);
    } else {
        extraDeckFaceDown.push_back(card);
    }
}

std::shared_ptr<Card> Player::removeFromExtraDeck(size_t index, bool faceUp) {
    auto& targetVector = faceUp ? extraDeckFaceUp : extraDeckFaceDown;
    if (index >= targetVector.size()) return nullptr;
    auto card = targetVector[index];
    targetVector.erase(targetVector.begin() + index);
    return card;
}

bool Player::removeFromExtraDeck(std::shared_ptr<Card> card) {
    auto itDown = std::find(extraDeckFaceDown.begin(), extraDeckFaceDown.end(), card);
    if (itDown != extraDeckFaceDown.end()) {
        extraDeckFaceDown.erase(itDown);
        return true;
    }
    auto itUp = std::find(extraDeckFaceUp.begin(), extraDeckFaceUp.end(), card);
    if (itUp != extraDeckFaceUp.end()) {
        extraDeckFaceUp.erase(itUp);
        return true;
    }
    return false;
}

void Player::addCardToHand(std::shared_ptr<Card> card) {
    if (card) {
        claim(card, LocationType::HAND);
        hand.push_back(card);
    }
}

std::shared_ptr<Card> Player::removeCardFromHand(size_t index) {
    if (index >= hand.size()) return nullptr;
    auto card = hand[index];
    hand.erase(hand.begin() + index);
    return card;
}

bool Player::removeCardFromHand(std::shared_ptr<Card> card) {
    auto it = std::find(hand.begin(), hand.end(), card);
    if (it != hand.end()) {
        hand.erase(it);
        return true;
    }
    return false;
}

void Player::sendToGraveyard(std::shared_ptr<Card> card) {
    if (card) {
        claim(card, LocationType::GRAVEYARD);
        graveyard.push_back(card);
    }
}

bool Player::removeFromGraveyard(std::shared_ptr<Card> card) {
    auto it = std::find(graveyard.begin(), graveyard.end(), card);
    if (it != graveyard.end()) {
        graveyard.erase(it);
        return true;
    }
    return false;
}

void Player::banishCard(std::shared_ptr<Card> card, bool faceDown) {
    if (!card) return;
    claim(card, faceDown ? LocationType::BANISHED_FACEDOWN : LocationType::BANISHED_FACEUP);
    if (faceDown) {
        banishedFaceDown.push_back(card);
    } else {
        banishedFaceUp.push_back(card);
    }
}

bool Player::removeFromBanished(std::shared_ptr<Card> card) {
    auto itUp = std::find(banishedFaceUp.begin(), banishedFaceUp.end(), card);
    if (itUp != banishedFaceUp.end()) {
        banishedFaceUp.erase(itUp);
        return true;
    }
    auto itDown = std::find(banishedFaceDown.begin(), banishedFaceDown.end(), card);
    if (itDown != banishedFaceDown.end()) {
        banishedFaceDown.erase(itDown);
        return true;
    }
    return false;
}

const std::vector<std::shared_ptr<Card>>& Player::getMainDeck() const { return mainDeck; }
const std::vector<std::shared_ptr<Card>>& Player::getHand() const { return hand; }
const std::vector<std::shared_ptr<Card>>& Player::getGraveyard() const { return graveyard; }
const std::vector<std::shared_ptr<Card>>& Player::getExtraDeck() const { return extraDeckFaceDown; }
const std::vector<std::shared_ptr<Card>>& Player::getExtraDeckFaceUp() const { return extraDeckFaceUp; }
const std::vector<std::shared_ptr<Card>>& Player::getBanishedFaceUp() const { return banishedFaceUp; }
const std::vector<std::shared_ptr<Card>>& Player::getBanishedFaceDown() const { return banishedFaceDown; }

int Player::getDeckCount() const { return static_cast<int>(mainDeck.size()); }
int Player::getExtraDeckCount() const { return static_cast<int>(extraDeckFaceDown.size()); }
int Player::getExtraDeckFaceUpCount() const { return static_cast<int>(extraDeckFaceUp.size()); }
int Player::getGraveyardCount() const { return static_cast<int>(graveyard.size()); }
int Player::getBanishedFaceUpCount() const { return static_cast<int>(banishedFaceUp.size()); }
int Player::getBanishedFaceDownCount() const { return static_cast<int>(banishedFaceDown.size()); }
int Player::getHandCount() const { return static_cast<int>(hand.size()); }

int Player::getNormalSummonsLeft() const { return normalSummonsLeft; }
void Player::resetNormalSummons(int count) { normalSummonsLeft = count; }
void Player::useNormalSummon() { if (normalSummonsLeft > 0) normalSummonsLeft--; }
