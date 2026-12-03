# MotoLink · checkpoint 007

Ramo remoto di ripresa: `origin/feat/ios-debug` in `Pietrorocchi21/motolink`. Base verificata: `0c80075207e6499b11f96b046e2721eec262b6fe` sul ramo `test/android-catalog-retry`. [Checkpoint 006](https://github.com/Pietrorocchi21/motolink/blob/0c80075207e6499b11f96b046e2721eec262b6fe/HANDOFF.md)

## Progetto e comandi

Il commit `853b222bc7d366dcc2e25e6dc5dda97151b0a6bf` aggiunge il progetto Xcode, lo scheme condiviso, l’AppDelegate, il Podfile e le risorse in `app/ios/` dal template React Native 0.74.0 installato dal lockfile. Il target si chiama `MotoLink` e usa l’ID `com.motolink`. La registrazione JS e il catalogo in sola lettura restano quelli del checkpoint 006. Il modulo BLE, inutilizzato dal catalogo, è escluso dall’autolinking anche su iOS.

Il target Debug seleziona `Info-Debug.plist` con due eccezioni ATS per Metro e API locali, `localhost` e `127.0.0.1`. Il target Release usa `Info.plist` senza eccezioni ATS e carica il bundle incluso nell’app. La CI aggiunge un job macOS 15 con Xcode 16.2 dopo lo smoke Android; la destinazione è un simulatore arm64 generico e la compilazione disabilita la firma. I comandi sono in [app/README.md](app/README.md).

## Verifiche

In locale Linux, la CLI React Native ha individuato `app/ios/MotoLink.xcodeproj`. Verificati il parsing del progetto, i plist selezionati per Debug e Release, le eccezioni ATS, lo scheme, lo storyboard, le risorse e la corrispondenza `AppDelegate.moduleName` → `AppRegistry.registerComponent`. `npm --prefix app run typecheck` e `npm --prefix app test` sono passati (12/12). L’esecuzione della UI iOS resta un passo separato.

**Run #8 su GitHub Actions.** Build Android e prova su emulatore riuscite. Il job macOS ha completato installazione CocoaPods e salvataggio di `Podfile.lock`. Xcode è uscito con codice 65 durante «Build unsigned Debug for iOS Simulator». Le annotazioni del job riportano solo il codice; lettura integrale dei log via connettore interrotta (`Transport closed`), download dal terminale bloccato dal proxy (HTTP 403). La causa del compilatore è ancora da verificare. Lo stesso 403 ha impedito di copiare nel checkout il lockfile CocoaPods archiviato dal runner. Il passo Xcode ora usa `-quiet` e pubblica la prima riga di errore nelle annotazioni di Actions. [Job Xcode](https://github.com/Pietrorocchi21/motolink/actions/runs/47160664576/job/144452452324) · [Lockfile del run](https://github.com/Pietrorocchi21/motolink/actions/runs/47160664576/artifacts/15753667919)

Nel run diagnostico #9 CocoaPods e i due job Android sono passati. La prima riga di errore effettiva di Xcode è `MotoLink/LaunchScreen.storyboard: error: iOS 18.2 Platform Not Installed.` La compilazione dello storyboard con il toolchain 16.2 richiede la piattaforma corrispondente sul runner. La riga su `sendString:error:` è un warning di deprecazione. Prossima verifica circoscritta: installare il runtime per Xcode 16.2 prima della compilazione. [Log Xcode #9](https://github.com/Pietrorocchi21/motolink/actions/runs/47213735050/job/144640857551)

## Prossimi passi

1. Validare una variante Android demo standalone con dati locali e bundle incluso, su un ramo separato.
2. Verificare la disponibilità della piattaforma iOS 18.2 e compilare nuovamente lo storyboard con Xcode 16.2.
3. Verificare l’eseguibile Debug per simulatore prima di provare l’avvio di MotoLink.
4. Dopo una build riuscita, eseguire dashboard → catalogo contro l’API locale su simulatore iOS.
