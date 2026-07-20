#ifndef SAVE_H
#define SAVE_H

#include "deck.h"

/* ".srs" sidecar next to the deck file; cards matched by id */
void save_load(Deck *d);
int  save_write(const Deck *d);

#endif
