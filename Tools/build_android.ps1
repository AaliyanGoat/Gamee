# Builds the Android version. Output: D:\StormRunBuild\Android_ASTC, log: Saved\Logs\pack_android.log
# Needs Android support for Unreal 5.8 (Epic Games Launcher > Unreal Engine > Library > 5.8 > Options > Android)
# and an Android SDK, NDK r27c and JDK 17. Those that come with Unity's Android module are the right versions.
param([string]$Out = 'D:\StormRunBuild', [string]$Config = 'Development', [string]$Android = '')
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path "$PSScriptRoot\..\Gamee.uproject").Path
$engine = 'C:\Program Files\Epic Games\UE_5.8\Engine'
if (-not (Test-Path "$engine\Binaries\Android\UnrealGame.target")) { throw 'Unreal 5.8 has no Android support yet. Add it in the Epic Games Launcher: Library > 5.8 > Options > Android.' }
if (-not $Android) { $Android = Get-ChildItem 'C:\Program Files\Unity\Hub\Editor\*\Editor\Data\PlaybackEngines\AndroidPlayer' -Directory | Select-Object -Last 1 -ExpandProperty FullName }
$env:ANDROID_HOME = "$Android\SDK"; $env:NDKROOT = "$Android\NDK"; $env:NDK_ROOT = $env:NDKROOT; $env:JAVA_HOME = "$Android\OpenJDK"
foreach ($p in $env:ANDROID_HOME, $env:NDKROOT, $env:JAVA_HOME) { if (-not (Test-Path $p)) { throw "Missing: $p" } }
$log = "$PSScriptRoot\..\Saved\Logs\pack_android.log"
$ErrorActionPreference = 'Continue'
& "$engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$project" -noP4 -utf8output -platform=Android -cookflavor=ASTC "-clientconfig=$Config" -build -cook -stage -pak -iostore -compressed -package -archive "-archivedirectory=$Out" -nocompileeditor -unattended *> $log
"exit $LASTEXITCODE"
Select-String $log -Pattern 'BUILD SUCCESSFUL|BUILD FAILED|error:|ERROR:|AutomationTool exiting' | Select-Object -Last 15 -ExpandProperty Line
