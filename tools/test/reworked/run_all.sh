#!/usr/bin/env bash
# run_all.sh <Base.apf> <folder with the five ZIPs> <kit folder with BARCOS and REFERENCIAS> <a profile user_data_reworked>
#            <a PNG with a clear background> <the game's extracted data, or -> <SDK source tree> <clang++> <new work folder> [live]
# Every test of the Reworked that needs no game window, on Linux. Prints what is wrong and one line for each test.
set -u
base=$1 zips=$2 kit=$3 profile=$4 png=$5 data=$6 sdk=$7 clang=$8 work=$9 live=${10:-}
t=$(cd "$(dirname "$0")" && pwd); app=$t/../../../app/src; mkdir "$work" || exit 9; cd "$work"
I="-I$app -I$sdk/include -I$sdk/thirdparty/stb -I$sdk/thirdparty/imgui -I$sdk/thirdparty/spdlog/include -I$sdk/thirdparty/fmt/include -I$sdk/thirdparty/tomlplusplus/include -I$sdk/thirdparty/libmspack/libmspack/mspack"
cxx="$clang --target=x86_64-linux-gnu -std=c++23 -O2 -DSPDLOG_HEADER_ONLY -DFMT_HEADER_ONLY $I"
$clang --target=x86_64-linux-gnu -O2 $I -x c -c "$sdk/thirdparty/libmspack/libmspack/mspack/lzxd.c" -o lzxd.o && $cxx -c "$t/lzx_decompress.cpp" -o lzx.o || exit 8
build() { $cxx ${2:-} "$t/$1.cpp" lzx.o lzxd.o -o "$1" -ldl -lpthread > "$1.build" 2>&1 || { echo "BUILD $1"; grep -m3 -E "error|undefined" "$1.build"; }; }
export -f build; export cxx t
printf '%s\n' akjb_test analysis_test balance_test challenges_test disk_test economy_test folders_test history_test mod_build_test mod_catalog_test mod_jets_test mod_skins_test mod_smoke_test mod_store_test mod_test mod_wears_test paint_share_test paint_test profile_change_test site_answer_test texture_test upgrades_test wallet_test | xargs -P 6 -I{} bash -c 'build {}'
build profile_start_test -Wl,--unresolved-symbols=ignore-all
build save_exchange -Wl,--unresolved-symbols=ignore-all
run() { local n=$1; shift; mkdir -p "w-$n"; local s=$SECONDS; timeout 100 "$@" > "$n.log" 2>&1; local r=$?; echo "$n: exit $r, $(grep -c '^ok' "$n.log") ok, $(grep -cE 'WRONG|BAD|FAIL' "$n.log") wrong, $((SECONDS - s)) s"; grep -m8 -E 'WRONG|BAD|FAIL' "$n.log"; }
run balance ./balance_test "$t/../../../docs/reworked/BARCOS-ORIGINAIS.csv"; run analysis ./analysis_test w-analysis; run challenges ./challenges_test w-challenges; run disk ./disk_test w-disk; run folders ./folders_test w-folders; run wallet ./wallet_test w-wallet; run upgrades ./upgrades_test w-upgrades; run history ./history_test w-history
run profile_change ./profile_change_test w-profile_change; run profile_start ./profile_start_test w-profile_start; run economy ./economy_test; (cd "$t/../../.." && run words python3 "$t/mod_words_check.py") 2>/dev/null; mv "$t/../../../words.log" . 2>/dev/null
python3 "$t/make_bad_mods.py" "$zips/Torque_28.zip" "$work/broken" > /dev/null
first=$(find "$kit/BARCOS" -name "*.glb" | sort | head -1); mkdir two; cp "$(dirname "$first")/mod.json" two/; python3 "$t/make_skins.py" "$first" two/boat.glb; run skins ./mod_skins_test "$base" skins.ppm two/boat.glb
[ -z "${HT_SKINS_GLB:-}" ] || run wears ./mod_wears_test "$base" "$HT_SKINS_GLB"
[ -z "${HT_SMOKE_GLB:-}" ] || run smoke ./mod_smoke_test "$base" "$HT_SMOKE_GLB"
python3 "$t/catalog_server.py" "$zips" 18931 > /dev/null 2>&1 & server=$!; sleep 1
{ run mod_store ./mod_store_test "$base" "$zips" broken w-mod_store/x & run catalog ./mod_catalog_test "$base" 18931 w-catalog/x & run jets ./mod_jets_test "$base" "$kit/REFERENCIAS/nitro_30fps.csv" "$kit/BARCOS" &
  run build ./mod_build_test "$base" w-build $(find "$kit/BARCOS" -name "*.glb") &
  run paint_share ./paint_share_test "$base" w-paint_share/x "$png" & [ -z "$live" ] || run live ./mod_catalog_test "$base" 0 w-live/x live & wait $(jobs -p | grep -v "^$server\$"); }
kill $server
python3 "$t/site_answer_server.py" 18932 > /dev/null 2>&1 & server=$!; sleep 1; run site_answer ./site_answer_test 18932; kill $server
mkdir -p lib/game_data; cp -r "$profile" lib/user_data_reworked; u=lib/user_data_reworked
sum() { cat $u/carteira.txt $u/last_choice.txt $u/garage/*.txt | sha256sum; }
before=$(sum); copy=$(./save_exchange lib reworked export "$work/copies")
echo changed > $u/garage/Vector.txt; sed -i '$d' $u/carteira.txt; ./save_exchange lib reworked import "$copy" > /dev/null
[ "$before" = "$(sum)" ] && echo "save_exchange: brought back whole" || echo "WRONG save_exchange: not the same"
cp -r "$copy" bad; sed -i '4s/own/oWn/' bad/carteira.txt; ./save_exchange lib reworked import bad > /dev/null 2>&1
[ "$before" = "$(sum)" ] && echo "save_exchange: a damaged copy changes nothing" || echo "WRONG save_exchange: a damaged copy came in"
if [ "$data" != - ]; then
  run akjb ./akjb_test $(find "$data" -type f -size -4M -path '*Asset*' | grep -E 'DBAsset|GenericAsset|ScreenAsset|UI' | head -200)
  run paint ./paint_test "$data" w-paint
  run texture ./texture_test $(find "$data/AkTextureAsset/Boats" -type f | head -60)
  # Thresher and N_PoliceA come out with another division of the same faces: two lines "not", expected.
  run shapes ./mod_test $(find "$data/AkCollisionMeshAsset" "$data/AkFluidsMeshAsset" -type f | grep Boats)
fi
