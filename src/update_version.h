#pragma once
// Build numbers increase independently on each release channel.
namespace update_version {
#ifdef GEO_STEAM_DECK
constexpr char channel[]="deck", tag[]="v1.4.0-deck.32";
constexpr unsigned build=1040032;
#else
constexpr char channel[]="windows", tag[]="v1.4.34";
constexpr unsigned build=1043400;
#endif
}
