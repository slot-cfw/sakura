#ifndef PD_GB_ITEMS_GEN_H
#define PD_GB_ITEMS_GEN_H

#include <stdint.h>

struct pd_gb_item_code { uint32_t at; const char* hex; };

struct pd_gb1_items {
    const struct pd_gb_item_code* code;
    uint32_t at;
    uint32_t removeItem;
    uint32_t addItem;
    uint32_t ret;
    uint32_t whichPokemon;
    uint32_t itemQuantity;
    uint32_t numBagItems;
    uint32_t partyCount;
    uint32_t repelSteps;
    uint32_t technicalMachines;
    uint32_t pokedexOrder;
    uint32_t mewBaseStats;
    uint32_t baseStats;
    uint32_t playDefaultMusic;
    uint32_t loadPlayerSpriteGraphics;
    uint32_t bikeRidingTilesets;
    uint32_t curMap;
    uint32_t curMapTileset;
    uint32_t walkBikeSurfState;
    uint32_t statusFlags6;
    uint32_t bankswitch;
    uint32_t textIdInit;
    uint32_t useItem;
    uint32_t whiteOutWithDelay3;
    uint32_t restoreScreenTiles;
    uint32_t loadGbPal;
    uint32_t initMapSprites;
    uint32_t initMapSpritesBank;
    uint32_t loadCurrentMapView;
    uint32_t updateSprites;
    uint32_t curItem;
    uint32_t pseudoItemId;
    uint32_t curOpponent;
    uint32_t fontLoaded;
    uint32_t updateSpritesEnabled;
    uint32_t medicinePick;
    uint32_t evoStonePick;
    uint32_t evoStoneItemId;
    uint32_t clearSprites;
    uint32_t partyMenuInit;
    uint32_t drawPartyMenu;
    uint32_t partyMenuSavedItem;
    uint32_t partyMenuType;
    uint32_t statusFlags5;
    uint32_t evosMoves;
    uint32_t pikaPlayerName;
    uint32_t pikaPlayerId;
    uint32_t pikaHappiness;
    uint32_t pikaMood;
    uint32_t pikaEmotionModifier;
    uint32_t pikaSpawnState;
    uint32_t pikaHappinessTable;
    uint32_t pikaMoods;
};

extern const struct pd_gb1_items pd_gb1_items[];
extern const int pd_gb1_items_count;

struct pd_gb2_items {
    const struct pd_gb_item_code* code;
    uint32_t tossItem;
    uint32_t at;
    uint32_t healingHp;
    uint32_t statusHealing;
    uint32_t moves;
    uint32_t curItem;
    uint32_t curPartySpecies;
    uint32_t curPartyMon;
    uint32_t quantityChange;
    uint32_t repelEffect;
    uint32_t bikeFunction;
    uint32_t oldRodEffect;
    uint32_t reanchorMap;
    uint32_t queuedScript;
    uint32_t fieldMoveSucceeded;
    uint32_t usingItemWithSelect;
    uint32_t useRegisteredItem;
    uint32_t tmOpenText;
    uint32_t tmGetMoveName;
    uint32_t tmCopyName1;
    uint32_t tmCloseText;
    uint32_t tmGetTmhmItemMove;
    uint32_t tmTeach;
    uint32_t tmBaseData;
    uint32_t tmTmHmMoves;
    uint32_t tmTempTmhm;
    uint32_t tmPutativeTmhmMove;
    uint32_t tmOptions;
    uint32_t statBoosterParams;
    uint32_t updateStatsAfterItem;
    uint32_t happinessChanges;
    uint32_t partyFadeToMenu;
    uint32_t partyCloseSubmenu;
    uint32_t partyClearBgPalettes;
    uint32_t partyWaitBgMap;
    uint32_t partySetDefaultBgpAndObp;
    uint32_t partyGetSgbLayout;
    uint32_t partyDelayFrame;
    uint32_t partyLoadPartyMenuGfx;
    uint32_t partyInitPartyMenuWithCancel;
    uint32_t partyInitPartyMenuGfx;
    uint32_t partyWritePartyMenuTilemap;
    uint32_t partyPlacePartyMenuText;
    uint32_t partyRareCandyEffect;
    uint32_t partyEvoStoneEffect;
    uint32_t partyEvosAttacksPointers;
    uint32_t partyPartyMenuActionText;
    uint32_t partyPartyMenuCursor;
    uint32_t routine;
};

extern const struct pd_gb2_items pd_gb2_items[];
extern const int pd_gb2_items_count;

struct pd_gb1_boxes {
    const struct pd_gb_item_code* code;
    uint32_t moveMon;
    uint32_t removePokemon;
    uint32_t bankswitch;
    uint32_t setMapTextPointer;
    uint32_t changeBoxEntry;
    uint32_t emptyAllBoxes;
    uint32_t curPartySpecies;
    uint32_t whichPokemon;
    uint32_t moveMonType;
    uint32_t curMapTextPtr;
    uint32_t partyCount;
    uint32_t curBox;
    uint32_t activeBox;
};

extern const struct pd_gb1_boxes pd_gb1_boxes[];
extern const int pd_gb1_boxes_count;

struct pd_gb2_boxes {
    const struct pd_gb_item_code* code;
    uint32_t send;
    uint32_t remove;
    uint32_t saveBox;
    uint32_t saveGame;
    uint32_t loadBox;
    uint32_t curPartySpecies;
    uint32_t curPartyMon;
    uint32_t withdrawDeposit;
    uint32_t playerId;
    uint32_t savedPlayerId;
    uint32_t saveCheck;
    uint32_t curBox;
    uint32_t activeBox;
    uint32_t boxNames;
};

extern const struct pd_gb2_boxes pd_gb2_boxes[];
extern const int pd_gb2_boxes_count;

#endif
