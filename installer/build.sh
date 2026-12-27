#!/bin/sh
# Builds out/FrontschweinCore-Setup.exe from source. Needs the .NET 8 SDK (Microsoft's, or with the WindowsDesktop
# SDK), gcc-mingw-w64-i686, nsis, curl and unzip. The third-party files are downloaded from their official releases
# and only used if their checksums match.
set -eu
cd "$(dirname "$0")/.."
out=$PWD/out; dl=$out/download; stage=$out/stage
rm -rf "$stage" "$out/launcher"; mkdir -p "$dl" "$stage/Launcher/dgVoodoo" "$stage/Launcher/Lizenzen" "$stage/Spiel"

fetch() {   # url file sha256
    [ -f "$dl/$2" ] || curl -fsSL -o "$dl/$2" "$1"
    echo "$3  $dl/$2" | sha256sum -c --quiet
}
fetch https://github.com/Torisutan/HogsFix/releases/download/v0.1/HogsFix-0.1.zip HogsFix-0.1.zip \
      60e4d126f92654cea04b0abc7a7511fa54bff0fc18c6c68ff5208cdebfb935e7
fetch https://github.com/dege-diosg/dgVoodoo2/releases/download/v2.87.8/dgVoodoo2_87_8.zip dgVoodoo2_87_8.zip \
      8f711a0cadd8d9b74a5092c2cc2805a07c5ace9940d5acd5e2eaf8007c979b9f

sh plugin/build.sh
dotnet build src -c Release -o "$out/launcher" --nologo -v quiet
version=$(sed -n 's:.*<Version>\(.*\)</Version>.*:\1:p' src/FCLauncher.csproj)

cp "$out/launcher/FCLauncher.exe" "$out/launcher/FCLauncher.exe.config" "$stage/Launcher/"
unzip -q -o -j "$dl/dgVoodoo2_87_8.zip" MS/x86/DDraw.dll MS/x86/D3DImm.dll dgVoodoo.conf -d "$stage/Launcher/dgVoodoo"
unzip -q -o "$dl/HogsFix-0.1.zip" -d "$stage/Spiel"
mv "$stage/Spiel/README.txt" "$stage/Spiel/HogsFix-README.txt"
cp "$stage/Spiel/HogsFix.ini" "$out/HogsFix.ini.orig"
# as tested with the launcher: in a window, with a log for bug reports
sed -i 's/^Log=0/Log=1/; s/^Windowed=0/Windowed=1/' "$stage/Spiel/HogsFix.ini"
grep -q '^Log=1' "$stage/Spiel/HogsFix.ini"; grep -q '^Windowed=1' "$stage/Spiel/HogsFix.ini"
# the same files again next to the launcher, for the copy it makes itself from a GOG or Steam folder
mkdir -p "$stage/Launcher/Mod"; cp "$stage/Spiel/"* "$stage/Launcher/Mod/"
cp installer/lizenzen/*.txt src/assets/fonts/OFL-*.txt plugin/assets/OFL-ChakraPetch.txt "$stage/Launcher/Lizenzen/"
cp LICENSE "$stage/Launcher/Lizenzen/FrontschweinCore-MIT.txt"

makensis -V2 -DVERSION="$version" -DSTAGE="$stage" -DOUTFILE="$out/FrontschweinCore-Setup.exe" installer/setup.nsi
echo "out/FrontschweinCore-Setup.exe ($version)"
