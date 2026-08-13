# Publier une version

1. Mettre à jour `project(... VERSION ...)` dans `CMakeLists.txt` — c’est la **seule** source de vérité. `configure_file` la propage à `version.hpp` (interface et CLI) et à `DragonVMTools.rc` (métadonnées Windows). Renseigner ensuite `CHANGELOG.md`.
2. Configurer MSVC x64 et générer un build Release propre.
3. Exécuter `ctest --output-on-failure` et le contrôle manuel du dashboard, dans les deux langues.
4. Tester chaque adaptateur installé avec une VM de démonstration non sensible, en mode clone puis en mode snapshot.
5. Vérifier la version Windows, l’architecture x64 et l’absence de DLL runtime requise.
6. Copier uniquement l’exécutable Release validé dans `dist` et calculer son SHA-256.
7. Étiqueter le dépôt (`git tag -a vX.Y.Z`) et pousser la branche puis le tag.

Commande de référence :

```powershell
cmake -S . -B build-msvc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-msvc --parallel
ctest --test-dir build-msvc --output-on-failure
Get-FileHash dist\DragonVMTools.exe -Algorithm SHA256
```

Le script `scripts/build-release.ps1` automatise ce flux. Il peut être lancé depuis un PowerShell normal ; une compilation élevée n'est pas requise. Si une politique interne l'impose, ouvrez PowerShell en administrateur puis exécutez le même script.
