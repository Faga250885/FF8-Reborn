#pragma once
// Build numbers increase independently on each release channel.
namespace update_version {
#ifdef GEO_STEAM_DECK
constexpr char channel[]="deck", tag[]="v1.9.1-deck.1";
constexpr unsigned build=1090101;
#else
constexpr char channel[]="windows", tag[]="v1.9.1";
constexpr unsigned build=1090100;
#endif
}
