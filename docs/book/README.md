# The Nili book

This book teaches Nili from the first program to a kernel. Read it in order: every chapter only uses what came
before. [language.md](../language.md) is the reference with every rule, and [why.md](../why.md) explains the
ideas behind the language.

1. [Getting started](01-getting-started.md)
2. [Values and variables](02-values.md)
3. [Functions and control flow](03-functions.md)
4. [Structs, enums and match](04-structs-and-enums.md)
5. [Ownership](05-ownership.md)
6. [Text, lists and maps](06-collections.md)
7. [When things go wrong](07-errors.md)
8. [Programs in many files](08-modules.md)
9. [Many things at once](09-threads.md)
10. [Close to the machine](10-low-level.md)

Every example marked as Nili code in this book is a whole program, and `make test` builds it. When the book shows
what a program prints, the test runs the program and checks that it prints exactly that. So the examples always
work with the compiler in this repository.
