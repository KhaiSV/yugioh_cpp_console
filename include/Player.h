#pragma once
#include <string>
#include <vector>
#include <memory>
#include "Card.h"
#include "MonsterCard.h"
#include "CardLocation.h"

class Player {
private:
    std::string name;
    int lp;
    std::vector<std::shared_ptr<Card>> mainDeck;
    std::vector<std::shared_ptr<Card>> hand;
    std::vector<std::shared_ptr<Card>> graveyard;
    std::vector<std::shared_ptr<Card>> extraDeckFaceDown;
    std::vector<std::shared_ptr<Card>> extraDeckFaceUp; // Pendulum monsters sent to Extra Deck
    std::vector<std::shared_ptr<Card>> banishedFaceUp;
    std::vector<std::shared_ptr<Card>> banishedFaceDown;
    int normalSummonsLeft;
    int index;          // 0 / 1 seat at the table, -1 = unassigned (cards keep their own owner)

    void claim(const std::shared_ptr<Card>& card, LocationType loc);

public:
    Player(std::string name, int index = -1);

    std::string getName() const;
    int getLP() const;
    void modifyLP(int amount);

    // Deck operations
    // Returns false if the deck ran out before all cards were drawn (decking out = loss)
    bool draw(int count = 1);
    void addCardToDeck(std::shared_ptr<Card> card, DeckPlacement placement = DeckPlacement::SHUFFLE);
    std::shared_ptr<Card> removeTopDeck();
    std::shared_ptr<Card> removeBottomDeck();
    bool removeCardFromDeck(std::shared_ptr<Card> card);
    void shuffleDeck();

    // Extra Deck operations
    void addCardToExtraDeck(std::shared_ptr<Card> card, bool faceUp = false);
    std::shared_ptr<Card> removeFromExtraDeck(size_t index, bool faceUp = false);
    bool removeFromExtraDeck(std::shared_ptr<Card> card);

    // Hand operations
    void addCardToHand(std::shared_ptr<Card> card);
    std::shared_ptr<Card> removeCardFromHand(size_t index);
    bool removeCardFromHand(std::shared_ptr<Card> card);

    // Graveyard & Banished operations
    void sendToGraveyard(std::shared_ptr<Card> card);
    bool removeFromGraveyard(std::shared_ptr<Card> card);

    void banishCard(std::shared_ptr<Card> card, bool faceDown = false);
    bool removeFromBanished(std::shared_ptr<Card> card);

    // Getters for vectors
    const std::vector<std::shared_ptr<Card>>& getMainDeck() const;
    const std::vector<std::shared_ptr<Card>>& getHand() const;
    const std::vector<std::shared_ptr<Card>>& getGraveyard() const;
    const std::vector<std::shared_ptr<Card>>& getExtraDeck() const; // face-down extra deck
    const std::vector<std::shared_ptr<Card>>& getExtraDeckFaceUp() const;
    const std::vector<std::shared_ptr<Card>>& getBanishedFaceUp() const;
    const std::vector<std::shared_ptr<Card>>& getBanishedFaceDown() const;

    // Counts
    int getDeckCount() const;
    int getExtraDeckCount() const;
    int getExtraDeckFaceUpCount() const;
    int getGraveyardCount() const;
    int getBanishedFaceUpCount() const;
    int getBanishedFaceDownCount() const;
    int getHandCount() const;

    // Turn tracking
    int getNormalSummonsLeft() const;
    void resetNormalSummons(int count = 1);
    void useNormalSummon();
};
