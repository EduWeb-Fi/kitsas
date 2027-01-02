# Requires PowerShell 7. All generated files go under OutputDir.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$QtDir,
    [Parameter(Mandatory)][string]$OutputDir,
    [switch]$FinvoiceOnly
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$QtDir = (Resolve-Path $QtDir).Path
$output = New-Item -ItemType Directory -Force -Path $OutputDir
$work = New-Item -ItemType Directory -Path (Join-Path $output.FullName ([guid]::NewGuid().ToString('N')))
$package = New-Item -ItemType Directory -Path (Join-Path $work.FullName 'Kitsas')

function Invoke-Native {
    param([string]$Command, [string[]]$Arguments)
    & $Command @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Command exited with code $LASTEXITCODE" }
}

$vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Visual Studio 2022 with the x64 MSVC C++ tools is required.' }
$vsdev = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$compilerEnvironment = & cmd.exe /d /c ('call "{0}" -no_logo -arch=x64 -host_arch=x64 && set' -f $vsdev)
if ($LASTEXITCODE -ne 0) { throw 'Failed to initialize the MSVC x64 environment.' }
foreach ($line in $compilerEnvironment) {
    if ($line -match '^([^=]+)=(.*)$') {
        Set-Item -LiteralPath "Env:$($Matches[1])" -Value $Matches[2]
    }
}

$qtBin = Join-Path $QtDir 'bin'
$qmake = Join-Path $qtBin 'qmake.exe'
$toolchainPath = $env:Path
$env:Path = "$qtBin;$toolchainPath"
Invoke-Native $qmake @('-v')

$openJpegZip = Join-Path $work.FullName 'openjpeg.zip'
$openJpegName = 'openjpeg-v2.5.0-windows-x64'
Invoke-WebRequest "https://github.com/uclouvain/openjpeg/releases/download/v2.5.0/$openJpegName.zip" -OutFile $openJpegZip
$expectedHash = '44C72CEA3C4F386E48E5F770131829C3FE6312152EBA170BD602A93EC613E93B'
if ((Get-FileHash -LiteralPath $openJpegZip -Algorithm SHA256).Hash -ne $expectedHash) {
    throw 'OpenJPEG ZIP checksum mismatch.'
}
Expand-Archive -LiteralPath $openJpegZip -DestinationPath $work.FullName
$openJpeg = Join-Path $work.FullName $openJpegName
$openJpegQmake = $openJpeg.Replace('\', '/')
$openJpegFlags = @(('LIBS+=-L"{0}/lib"' -f $openJpegQmake), ('INCLUDEPATH+="{0}/include/openjpeg-2.5"' -f $openJpegQmake))
$env:Path = "$(Join-Path $openJpeg 'bin');$env:Path"

$jomZip = Join-Path $work.FullName 'jom.zip'
$jomDir = Join-Path $work.FullName 'jom'
Invoke-WebRequest 'https://download.qt.io/official_releases/jom/jom_1_1_4.zip' -OutFile $jomZip
if ((Get-FileHash -LiteralPath $jomZip -Algorithm SHA256).Hash -ne 'D533C1EF49214229681E90196ED2094691E8C4A0A0BEF0B2C901DEBCB562682B') {
    throw 'jom ZIP checksum mismatch.'
}
Expand-Archive -LiteralPath $jomZip -DestinationPath $jomDir
$jom = Join-Path $jomDir 'jom.exe'
$parallelJobs = [Math]::Min(4, [Environment]::ProcessorCount).ToString()

$minizZip = Join-Path $work.FullName 'miniz-3.1.2.zip'
$env:KITSAS_MINIZ_DIR = Join-Path $work.FullName 'miniz'
Invoke-WebRequest 'https://github.com/richgel999/miniz/releases/download/3.1.2/miniz-3.1.2.zip' -OutFile $minizZip
if ((Get-FileHash -LiteralPath $minizZip -Algorithm SHA256).Hash -ne 'F0446D863F9C19926AD9483C523FDC42E42B8D4A6A431D27E09D49C79A140D9A') {
    throw 'miniz ZIP checksum mismatch.'
}
Expand-Archive -LiteralPath $minizZip -DestinationPath $env:KITSAS_MINIZ_DIR

function Build-Project {
    param([string]$Project, [string[]]$QmakeFlags = @())
    $target = [IO.Path]::GetFileNameWithoutExtension($Project)
    $directory = New-Item -ItemType Directory -Path (Join-Path $work.FullName "build-$target")
    Push-Location $directory.FullName
    try {
        $qmakeArgs = @(
            '-spec', 'win32-msvc', (Join-Path $repo $Project), '-after',
            'CONFIG-=debug debug_and_release', 'CONFIG+=release c++17',
            'QMAKE_CXXFLAGS+=/utf-8'
        ) + $QmakeFlags
        Invoke-Native $qmake $qmakeArgs | Out-Host
        Invoke-Native $jom @('/NOLOGO', '-j', $parallelJobs) | Out-Host
        $exe = Get-ChildItem -LiteralPath $directory.FullName -Recurse -Filter "$target.exe"
        if (@($exe).Count -ne 1) { throw "Expected one $target.exe in $directory." }
        return $exe.FullName
    } finally {
        Pop-Location
    }
}

if ((Get-FileHash -LiteralPath (Join-Path $repo 'kitsas/finvoice/Finvoice3.0.xsd')).Hash -ne '03BA971B4EEB002E06E7D503A89ED58B67CF0516284B206BF25F664799D3B4C8') {
    throw 'Unexpected Finvoice 3.0 schema revision.'
}
if ($FinvoiceOnly) {
    $codec = Build-Project 'unittest/finvoice/finvoice.pro'
    $results = Join-Path $work.FullName 'finvoice-tests.txt'
    Invoke-Native $codec @('-o', "$results,txt")
    Get-Content -LiteralPath $results
    foreach ($test in @('tiedostovienti', 'zipVienti', 'ostolaskuXml', 'ostolaskuZip', 'luonnosTuonti')) {
        if (!(Select-String -LiteralPath $results -Pattern "PASS\s+: FinvoiceTest::$test\(" -Quiet)) {
            throw "The Finvoice test $test did not report a pass."
        }
    }
    return
}

$app = Build-Project 'kitsas/kitsas.pro' $openJpegFlags
Copy-Item -LiteralPath $app -Destination $package.FullName
$packagedExe = Join-Path $package.FullName 'kitsas.exe'
Invoke-Native (Join-Path $qtBin 'windeployqt.exe') @(
    '--release', '--no-compiler-runtime', '--dir', $package.FullName, $packagedExe
)
Copy-Item -LiteralPath (Join-Path $openJpeg 'bin/openjp2.dll') -Destination $package.FullName
$crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
Get-ChildItem -LiteralPath $crt -Filter '*.dll' | Copy-Item -Destination $package.FullName

foreach ($file in @('platforms/qwindows.dll', 'sqldrivers/qsqlite.dll', 'vcruntime140.dll', 'QtWebEngineProcess.exe', 'resources/qtwebengine_resources.pak')) {
    if (!(Test-Path -LiteralPath (Join-Path $package.FullName $file))) {
        throw "Deployment is missing $file."
    }
}
Copy-Item -LiteralPath (Join-Path $repo 'LICENSE') -Destination $package.FullName
Copy-Item -LiteralPath (Join-Path $env:KITSAS_MINIZ_DIR 'LICENSE') -Destination (Join-Path $package.FullName 'LICENSE-miniz.txt')

# Run the upstream QtTest projects with Qt 6-compatible declarations.
$env:QT_QPA_PLATFORM = 'offscreen'
try {
    foreach ($test in @('eurotest', 'tositerivitesti', 'viitetesti', 'ValidatorTest', 'KieliTesti', 'code128testi', 'laskuviivakoodi', 'inboxarkisto')) {
        $flags = if ($test -eq 'laskuviivakoodi') { $openJpegFlags } else { @() }
        $testExe = Build-Project "unittest/$test/$test.pro" $flags
        if ($test -eq 'laskuviivakoodi') {
            $results = Join-Path $work.FullName 'invoice-pdf-tests.txt'
            Invoke-Native $testExe @('-o', "$results,txt")
            Get-Content -LiteralPath $results
            if (!(Select-String -LiteralPath $results -Pattern 'PASS\s+: LaskuViivakoodiTesti::finvoiceLaskukuva\(' -Quiet)) {
                throw 'The Finvoice invoice PDF test did not report a pass.'
            }
        } else {
            Invoke-Native $testExe @()
        }
    }
} finally {
    Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
}

$header = Get-Content -LiteralPath (Join-Path $repo 'kitsas/versio.h') -Raw
$version = [regex]::Match($header, '(?m)^#define KITSAS_VERSIO\s+"([^"]+)"').Groups[1].Value
$build = [regex]::Match($header, '(?m)^#define KITSAS_BUILD\s+"([^"]+)"').Groups[1].Value
$ewHeader = Get-Content -LiteralPath (Join-Path $repo 'kitsas/ewversio.h') -Raw
$ewVersion = [regex]::Match($ewHeader, '(?m)^#define KITSAS_EW_VERSION\s+"([^"]+)"').Groups[1].Value
if (!$version -or !$build -or !$ewVersion) { throw 'Could not read the Kitsas and EW version headers.' }
$displayVersion = "$version EW $ewVersion"

# Ensure the deployed executable starts without the Qt SDK on PATH.
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
try {
    $versionOutput = Join-Path $work.FullName 'version.txt'
    $process = Start-Process -FilePath $packagedExe -ArgumentList '--version' -WorkingDirectory $package.FullName -WindowStyle Hidden -RedirectStandardOutput $versionOutput -PassThru
    if (!$process.WaitForExit(15000)) {
        Stop-Process -InputObject $process
        throw 'The deployed application timed out on --version.'
    }
    if ($process.ExitCode -ne 0) { throw "The deployed application failed on startup: $($process.ExitCode)" }
    if (!(Select-String -LiteralPath $versionOutput -SimpleMatch -Pattern $displayVersion -Quiet)) {
        throw "The packaged executable did not report $displayVersion."
    }

    if ($env:GITHUB_ACTIONS -eq 'true') {
        # Only preconfigure the fresh runner profile. Keep local user settings out of the build.
        $settingsKey = 'HKCU:\Software\Kitsas oy\Kitsas'
        New-Item -Path $settingsKey -Force | Out-Null
        New-ItemProperty -Path $settingsKey -Name 'uiKieli' -Value 'sv' -Force | Out-Null
        New-ItemProperty -Path $settingsKey -Name 'AuthKey' -Value 'test,placeholder' -Force | Out-Null
        $fixture = Join-Path $work.FullName 'smoke-test.kitsas'
        $smokeLog = Join-Path $work.FullName 'smoke-test.log'
        Copy-Item -LiteralPath (Join-Path $repo 'unittest/data/oy.kitsas') -Destination $fixture
        $listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
        $process = $null
        try {
            $listener.Start()
            $smokeArgs = '--api http://127.0.0.1:{0} --log "{1}" "{2}"' -f $listener.LocalEndpoint.Port, $smokeLog, $fixture
            $process = Start-Process -FilePath $packagedExe -ArgumentList $smokeArgs -WorkingDirectory $package.FullName -WindowStyle Hidden -PassThru
            $deadline = [DateTime]::UtcNow.AddSeconds(40)
            do {
                if ($process.HasExited) { throw "Kitsas exited while opening the fixture: $($process.ExitCode)" }
                $opened = (Test-Path -LiteralPath $smokeLog) -and
                    (Select-String -LiteralPath $smokeLog -Pattern '"/init ' -SimpleMatch -Quiet)
                if (!$opened) { Start-Sleep -Milliseconds 500 }
            } until ($opened -or [DateTime]::UtcNow -ge $deadline)
            if (!$opened) { throw 'The local Kitsas database did not reach the SQLite initialization route.' }
            # Allow the former 100 ms update and 500 ms login timers time to fire.
            Start-Sleep -Milliseconds 1000
            if ($process.HasExited) { throw 'Kitsas exited during the startup check.' }
            if ($listener.Pending()) { throw 'Kitsas contacted the cloud API during local startup.' }
            if ((Get-ItemPropertyValue -Path $settingsKey -Name 'uiKieli') -ne 'fi') {
                throw 'Kitsas did not start in Finnish.'
            }
            Write-Host 'Packaged Kitsas opened the SQLite fixture in Finnish without contacting the cloud API.'
        } finally {
            $listener.Stop()
            if ($process -and !$process.HasExited) { Stop-Process -InputObject $process }
        }
    }
} finally {
    $env:Path = "$qtBin;$toolchainPath"
}

$sha = Invoke-Native 'git.exe' @('-C', $repo, 'rev-parse', 'HEAD')
$buildId = if ($env:GITHUB_RUN_ID) { "$env:GITHUB_RUN_ID.$env:GITHUB_RUN_ATTEMPT" } else { 'local' }
$qtVersion = Invoke-Native $qmake @('-query', 'QT_VERSION')
@(
    "Kitsas-EW version: $displayVersion"
    "Upstream Kitsas version: $version $build"
    'Upstream baseline: 7ac5560d3f177d3a9b243b96c31520b955c6beb9'
    "Kitsas-EW build: $buildId"
    "Source commit: $sha"
    "Qt version: $qtVersion"
    "MSVC tools: $env:VCToolsVersion"
    "Windows SDK: $env:WindowsSDKVersion"
    'OpenJPEG: 2.5.0'
    'jom: 1.1.4'
    'miniz: 3.1.2'
) | Set-Content -LiteralPath (Join-Path $package.FullName 'BUILD-INFO.txt') -Encoding utf8

$zip = Join-Path $output.FullName "Kitsas-EW-$version-ew.$ewVersion-$($sha.Substring(0, 12))-$buildId-windows-x64.zip"
Compress-Archive -LiteralPath $package.FullName -DestinationPath $zip
Write-Host "Packaged $zip"
