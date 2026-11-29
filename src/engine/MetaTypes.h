#ifndef META_TYPES_H
#define META_TYPES_H

// Registers every payload of a queued signal. Call it once, before anything
// connects. The tests call it too, so they run as the application does. Where
// Qt 6 does not register a type by itself, the signal silently never arrives.
void registerMetaTypes();

#endif
