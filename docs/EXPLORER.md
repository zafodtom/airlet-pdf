# Náhledy PDF v Průzkumníku Windows 11

Airlet 0.7.1 poskytuje otevření PDF a ikonu souboru, nikoli COM rozšíření pro miniatury nebo panel náhledu. Miniatura v seznamu souborů (IThumbnailProvider) a panel náhledu (IPreviewHandler) jsou dvě odlišné funkce Windows.

## Výsledek kontroly instalátoru

- `installer/AirletPDF.iss` registruje vlastní ProgID `AirletPDF.Document`, příkaz otevření, ikonu, OpenWithProgids a Capabilities.
- Nezapisuje UserChoice, CLSID, PreviewHandlers ani `.pdf\shellex`; cizí rozšíření nemaže a nenahrazuje.
- Vlastní ProgID však nemá poskytovatele miniatur ani náhledu. Pokud byl poskytovatel registrován pouze pod ProgID předchozího výchozího prohlížeče, může po ruční změně výchozí aplikace na Airlet přestat být dostupný. Nejde tedy zaručit nezávislost na volbě prohlížeče.
- Poskytovatel registrovaný pro sdílený typ PDF může fungovat i s Airletem jako výchozí aplikací; záleží na registraci konkrétního poskytovatele.

Bez běhu na konkrétním Windows 11 a kontroly jeho registru nelze potvrdit příčinu konkrétního chybějícího náhledu. Kontrola zdrojů není funkční test Průzkumníka.

## Kontrola na cílovém PC

1. Rozlišit miniatury od pravého panelu náhledu. Pro miniatury vypnout „Vždy zobrazovat ikony, nikdy miniatury“; pro panel zapnout panel náhledu (Alt+P) a zobrazování obslužných rutin náhledu.
2. Ověřit lokální důvěryhodné syntetické PDF bez blokování ze stažení. U nedůvěryhodných souborů nevypínat ochranu plošně.
3. Porovnat stejný soubor s Airletem a předchozím prohlížečem nastaveným jako výchozí. Pokud náhled zmizí jen s Airletem, prověřit vazbu poskytovatele na ProgID.
4. Pouze čtením prověřit `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\.pdf\UserChoice` (ProgId) a příslušné `HKCR\<ProgId>\shellex`, `HKCR\.pdf\shellex` a `HKCR\SystemFileAssociations\.pdf\shellex`.
5. Klíč miniatur je `{e357fccd-a995-4576-b01f-234630154e96}`, klíč panelu náhledu `{8895b1c6-b41f-4c1c-a562-0d564250836f}`. Jejich hodnoty odkazují na CLSID skutečně nainstalovaného rozšíření. Nevkládat naslepo CLSID jiného PDF programu.

Vlastní poskytovatel náhledů pro Airlet by byl samostatná funkce vyžadující oddělené rozšíření a Windows testy; tato oprava ho nepřidává.

## Dokumentace Microsoft

- [Application Registration – association information and default programs](https://learn.microsoft.com/en-us/windows/win32/shell/app-registration)
- [Association Arrays](https://learn.microsoft.com/en-us/windows/win32/shell/fa-associationarray)
- [Thumbnail Handlers](https://learn.microsoft.com/en-us/windows/win32/shell/thumbnail-providers)
- [Registering a Preview Handler](https://learn.microsoft.com/en-us/windows/win32/shell/how-to-register-a-preview-handler)
