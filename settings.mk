# What sdk/component.mk has to know about slopdisk.

# The version of the next release, only here: slopdisk does not print one.
RELEASE_VERSION  := 0.1.1
RELEASE_PROGRAMS := slopdisk
RELEASE_SOURCES  := LICENSE $(wildcard slopdisk/*.[ch])
UBSAN_PROGRAMS   := slopdisk-steps-ubsan
