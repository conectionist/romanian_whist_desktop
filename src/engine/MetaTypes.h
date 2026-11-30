#ifndef META_TYPES_H
#define META_TYPES_H

// Registers every payload of a queued signal, for the application and the tests
// alike. Call it once, before anything connects. A type Qt 6 does not register by
// itself fails with "cannot queue argument of type X" on stderr, and a hang.
void registerMetaTypes();

#endif
