# Ověření 0.7.1

- Datum: 13. 12. 2026.
- Linux Debian 13 x64, GCC 14.2.0, Qt 6.8.2, Release, offscreen.
- PDFium chromium/8125, distribuční archiv ověřen proti SHA-256 z cmake/Pdfium.cmake.
- Čisté sestavení mimo starý build adresář; žádná změna připnutých Windows závislostí (Qt 6.8.3).
- CTest: 2/2 sady úspěšné. QtTest aplikace 87/87, aktualizace 23/23, bez vynechaných testů.

Nové kontroly: šipky ↑/↓ mění stránku v dokumentu, ale nezasahují do editace čísla stránky; přenos A4/A3/Letter/vlastního formátu s oběma orientacemi, zachování identifikátoru formátu i okrajů, odmítnutí neplatných nastavení; reálný pomocný proces vytvoří dvoustránkové A4 PDF o rozměrech 841,89 × 595,28 bodů na šířku a 595,28 × 841,89 bodů na výšku.

Příkaz: `ctest --test-dir /tmp/airlet-build --output-on-failure -C Release` s `QT_QPA_PLATFORM=offscreen` a cestami k lokálně rozbalenému Qt v prostředí.

Windows kompilace, interakce se systémovým tiskovým dialogem, fyzická tiskárna a Průzkumník Windows 11 nebyly v tomto prostředí funkčně ověřeny. Kontrola integrace Průzkumníka je audit zdrojů instalátoru a dokumentace Microsoft; viz docs/EXPLORER.md.
