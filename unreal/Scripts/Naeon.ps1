<#
.SYNOPSIS
Проверка ПК, установка нужных программ, сборка и запуск NAEON. Порядок работы описан в docs/ue5/SETUP.md.
.DESCRIPTION
Команда передаётся первым аргументом:
Check      показывает, что стоит на ПК и чего не хватает, ничего не меняя; так же без аргумента
Install    ставит недостающие Git, Visual Studio и Epic Games Launcher, нужны права администратора
Test       собирает проект и запускает автотест
Play       собирает проект и запускает игру
Коды возврата: 0 - готово, 1 - ошибка, 2 - не хватает программ.
#>
[CmdletBinding()]
param([ValidateSet('Check', 'Install', 'Test', 'Play')] [string]$Command = 'Check')

$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding $false } catch { Write-Verbose 'Нет консоли' }

$ProjectDir = Split-Path $PSScriptRoot
$Project = Join-Path $ProjectDir 'Naeon.uproject'
# Windows refuses to run script files directly unless the policy is changed.
$Self = "powershell -ExecutionPolicy Bypass -File `"$PSCommandPath`""
$VsInstaller = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'

# Epic, "Setting Up Visual Studio", UE 5.9.
$EngineVersion = '5.9'
$MinCompiler = [version]'14.44.35211'
$UnsupportedCompiler = [version]'14.51'
$MinSdk = [version]'10.0.22621'

function Show([string]$Mark, [string]$Name, [string]$Text) {
	$Colours = @{ 'ок' = 'Green'; '!' = 'Yellow'; 'нет' = 'Red'; '-' = 'Gray' }
	Write-Host ('{0,-4}' -f $Mark) -ForegroundColor $Colours[$Mark] -NoNewline
	Write-Host ('{0,-20} {1}' -f $Name, $Text)
}

function Get-UnrealEngine {
	$Found = @()
	$Manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
	if (Test-Path $Manifest) {
		$Found += (Get-Content $Manifest -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -like 'UE_*' } | ForEach-Object { $_.InstallLocation }
	}
	$Found += Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\*' -ErrorAction SilentlyContinue | ForEach-Object { $_.InstalledDirectory }
	$SourceBuilds = Get-Item 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
	if ($SourceBuilds) {
		$Found += $SourceBuilds.GetValueNames() | ForEach-Object { $SourceBuilds.GetValue($_) }
	}
	foreach ($Path in $Found | Where-Object { $_ } | ForEach-Object { $_.Replace('/', '\').TrimEnd('\') } | Sort-Object -Unique) {
		$VersionFile = Join-Path $Path 'Engine\Build\Build.version'
		if (Test-Path $VersionFile) {
			$Version = Get-Content $VersionFile -Raw | ConvertFrom-Json
			[pscustomobject]@{
				Path = $Path
				Version = '{0}.{1}.{2}' -f $Version.MajorVersion, $Version.MinorVersion, $Version.PatchVersion
				HasSource = Test-Path (Join-Path $Path 'Engine\Source\Runtime\Core\Public\CoreMinimal.h')
			}
		}
	}
}

function Get-ProjectEngine {
	Get-UnrealEngine | Where-Object { $_.Version -like "$EngineVersion.*" -and $_.HasSource } | Select-Object -First 1
}

function Get-VisualStudio {
	$VsWhere = Join-Path $VsInstaller 'vswhere.exe'
	if (-not (Test-Path $VsWhere)) {
		return
	}
	$Instances = & $VsWhere -products * -format json -utf8 | Out-String | ConvertFrom-Json
	foreach ($Instance in $Instances) {
		# The folder carries the version of the libraries, Epic's limits are about the compiler: 19.50.35740 is 14.50.35740.
		$Compilers = @(Get-ChildItem (Join-Path $Instance.installationPath 'VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe') -ErrorAction SilentlyContinue |
			ForEach-Object { [version]('14.{0}.{1}' -f $_.VersionInfo.FileMinorPart, $_.VersionInfo.FileBuildPart) })
		[pscustomobject]@{
			Name = $Instance.displayName
			Version = [version]$Instance.installationVersion
			Path = $Instance.installationPath
			Compilers = $Compilers
			IsSuitable = [bool]($Compilers | Where-Object { $_ -ge $MinCompiler -and $_ -lt $UnsupportedCompiler })
		}
	}
}

function Get-WindowsSdk {
	$Kits = Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue
	if ($Kits.KitsRoot10) {
		Get-ChildItem (Join-Path $Kits.KitsRoot10 'Include\10.*\um\windows.h') -ErrorAction SilentlyContinue | ForEach-Object { [version]$_.Directory.Parent.Name }
	}
}

function Get-Launcher {
	$env:ProgramFiles, ${env:ProgramFiles(x86)} |
		ForEach-Object { Get-ChildItem (Join-Path $_ 'Epic Games\Launcher\Portal\Binaries\Win*\EpicGamesLauncher.exe') -ErrorAction SilentlyContinue } |
		Select-Object -First 1
}

function Get-Missing {
	if (-not (Get-VisualStudio | Where-Object { $_.IsSuitable })) { 'компилятор MSVC' }
	if (-not (Get-WindowsSdk | Where-Object { $_ -ge $MinSdk })) { 'Windows SDK' }
	if (-not (Get-ProjectEngine)) { "Unreal Engine $EngineVersion" }
}

function Show-Computer {
	$Os = Get-CimInstance Win32_OperatingSystem
	$Release = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion').DisplayVersion
	Show $(if ([int]$Os.BuildNumber -ge 19045) { 'ок' } else { '!' }) 'Windows' "$($Os.Caption) $Release, сборка $($Os.BuildNumber)"

	$Cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
	Show '-' 'Процессор' "$($Cpu.Name.Trim()), ядер: $($Cpu.NumberOfCores)"

	$MemoryGb = [math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
	Show $(if ($MemoryGb -ge 32) { 'ок' } else { '!' }) 'Память' "$MemoryGb ГБ, Epic рекомендует 32"

	$Cards = if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) { & nvidia-smi '--query-gpu=name,driver_version,memory.total' '--format=csv,noheader,nounits' }
	if ("$Cards" -match ', \d+') {
		foreach ($Card in $Cards) {
			$Name, $Driver, $Mb = $Card -split ', '
			$Gb = [math]::Round($Mb / 1024)
			Show $(if ($Gb -ge 8) { 'ок' } else { '!' }) 'Видеокарта' "$Name, драйвер $Driver, $Gb ГБ, Epic рекомендует от 8"
		}
	}
	else {
		Get-CimInstance Win32_VideoController | ForEach-Object { Show '-' 'Видеокарта' "$($_.Name), драйвер $($_.DriverVersion)" }
	}

	$NeededGb = if (Get-ProjectEngine) { 30 } else { 100 }
	foreach ($Disk in Get-CimInstance Win32_LogicalDisk -Filter 'DriveType=3') {
		$FreeGb = [math]::Round($Disk.FreeSpace / 1GB)
		Show $(if ($FreeGb -ge $NeededGb) { 'ок' } else { '!' }) "Диск $($Disk.DeviceID)" "свободно $FreeGb из $([math]::Round($Disk.Size / 1GB)) ГБ, с запасом нужно $NeededGb"
	}

	foreach ($Engine in Get-UnrealEngine) {
		$Note = if (-not $Engine.HasSource) { ', без компонента Engine Source' }
		Show $(if ($Engine.Version -like "$EngineVersion.*" -and $Engine.HasSource) { 'ок' } else { '-' }) 'Unreal Engine' "$($Engine.Version), $($Engine.Path)$Note"
	}
	foreach ($Studio in Get-VisualStudio) {
		Show $(if ($Studio.IsSuitable) { 'ок' } else { '-' }) 'Visual Studio' "$($Studio.Name) $($Studio.Version), MSVC: $($Studio.Compilers -join ', ')"
	}
	foreach ($Sdk in Get-WindowsSdk) {
		Show $(if ($Sdk -ge $MinSdk) { 'ок' } else { '-' }) 'Windows SDK' "$Sdk"
	}

	$Launcher = Get-Launcher
	if ($Launcher) { Show 'ок' 'Epic Launcher' $Launcher.FullName } else { Show '-' 'Epic Launcher' 'не найден' }
	if (Get-Command git -ErrorAction SilentlyContinue) {
		Show 'ок' 'Git' (& git --version)
		# Through cmd: Windows PowerShell turns a redirected error stream into an exception.
		$Lfs = & cmd /c 'git lfs version 2>nul'
		Show '-' 'Git LFS' $(if ($Lfs) { $Lfs } else { 'не найден, проекту не нужен' })
	}
	else {
		Show '!' 'Git' 'не найден'
	}
	Get-Missing | ForEach-Object { Show 'нет' $_ 'без этого проект не соберётся' }
}

function Start-Installer([string]$File, [string]$Arguments, [string]$Log) {
	Write-Host "> $File $Arguments"
	$Redirect = if ($Log) { @{ RedirectStandardOutput = $Log } } else { @{} }
	$Process = Start-Process $File -ArgumentList $Arguments -Wait -PassThru -NoNewWindow @Redirect
	# 3010 is "restart to finish", the other number is the same answer from winget.
	if ($Process.ExitCode -in 3010, -1978334967) {
		Write-Host 'Установлено, для завершения нужна перезагрузка.' -ForegroundColor Yellow
	}
	elseif ($Process.ExitCode -ne 0) {
		throw "Установка не прошла, код $($Process.ExitCode): $File $Arguments"
	}
}

function Install-FromWinget([string]$Id, [string]$Options) {
	if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
		throw 'Не найден winget. Он входит в «Установщик приложения» из Microsoft Store.'
	}
	Start-Installer 'winget' "install -e --id $Id --accept-package-agreements --accept-source-agreements $Options"
}

function Install-Missing {
	$User = New-Object Security.Principal.WindowsPrincipal ([Security.Principal.WindowsIdentity]::GetCurrent())
	if (-not $User.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
		throw 'Для установки откройте PowerShell от имени администратора.'
	}

	if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
		Install-FromWinget 'Git.Git' '--silent'
	}

	if (Get-Missing | Where-Object { $_ -notlike 'Unreal Engine*' }) {
		$Config = Join-Path $PSScriptRoot 'naeon.vsconfig'
		$Studio = Get-VisualStudio | Where-Object { $_.Version -ge [version]'17.14' } | Sort-Object Version | Select-Object -Last 1
		if ($Studio) {
			# Without a log file the installer prints hundreds of lines into the console.
			Start-Installer (Join-Path $VsInstaller 'setup.exe') "modify --installPath `"$($Studio.Path)`" --config `"$Config`" --passive --norestart" (Join-Path $env:TEMP 'naeon-visual-studio.log')
		}
		else {
			Install-FromWinget 'Microsoft.VisualStudio.Community' "--override `"--passive --norestart --wait --config \`"$Config\`"`""
		}
	}

	if (-not (Get-ProjectEngine) -and -not (Get-Launcher)) {
		Install-FromWinget 'EpicGames.EpicGamesLauncher' '--silent'
	}
	$env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
}

function Invoke-Build([string]$EnginePath) {
	& (Join-Path $EnginePath 'Engine\Build\BatchFiles\Build.bat') NaeonEditor Win64 Development "-Project=$Project" -WaitMutex
	if ($LASTEXITCODE -ne 0) {
		throw "Сборка не прошла, код $LASTEXITCODE."
	}
}

function Invoke-SliceTest([string]$EnginePath) {
	# A new folder for every run, so that an old report is never read as a new one.
	$Results = Join-Path $ProjectDir ('Saved\SliceTest\{0:yyyy-MM-dd-HH-mm-ss}' -f (Get-Date))
	$Shots = Join-Path $ProjectDir 'Saved\Slice'
	New-Item $Results -ItemType Directory | Out-Null
	if (Test-Path $Shots) {
		Remove-Item $Shots -Recurse -Force
	}

	# Each test starts its own game: the gate test needs the ship at the spawn gate, and the slice ends on foot.
	$Failed = $false
	foreach ($Name in @('Naeon.Slice.GateToNeighbourPad', 'Naeon.Gate.ArkToHeliosAndBack', 'Naeon.Jump.ArkToHeliosAndBack')) {
		$Folder = Join-Path $Results ($Name.Split('.')[-1])
		New-Item $Folder -ItemType Directory | Out-Null
		$Arguments = "`"$Project`" -game -RenderOffScreen -ResX=1920 -ResY=1080 -ForceRes -unattended -nosplash -nosound " +
			"-ExecCmds=`"Automation RunTest $Name;Quit`" -ReportExportPath=`"$Folder`" -abslog=`"$Folder\Naeon.log`""
		$Process = Start-Process (Join-Path $EnginePath 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') -ArgumentList $Arguments -PassThru -NoNewWindow
		# Without this read Windows PowerShell loses the exit code.
		$null = $Process.Handle
		# The first start compiles the engine's shaders.
		if (-not $Process.WaitForExit(60 * 60 * 1000)) {
			$Process.Kill()
			throw "Автотест не закончился за час. Журнал: $Folder\Naeon.log"
		}
		if (Test-Path $Shots) {
			Move-Item (Join-Path $Shots '*') $Folder
		}

		$Index = Join-Path $Folder 'index.json'
		if (-not (Test-Path $Index)) {
			throw "Игра закрылась без отчёта, код $($Process.ExitCode). Журнал: $Folder\Naeon.log"
		}
		$Report = Get-Content $Index -Raw -Encoding UTF8 | ConvertFrom-Json
		foreach ($Test in $Report.tests) {
			Write-Host "`n$($Test.fullTestPath): $($Test.state)"
			$Test.entries | ForEach-Object { Write-Host "  $($_.event.type): $($_.event.message)" }
		}
		if ($Report.failed -or $Report.notRun -or -not ($Report.succeeded + $Report.succeededWithWarnings)) {
			$Failed = $true
		}
	}
	Write-Host "`nОтчёт, журнал и снимки: $Results"
	if ($Failed) {
		throw 'Автотест не пройден.'
	}
	Write-Host 'Автотест пройден.' -ForegroundColor Green
}

trap {
	Write-Host "`n$_" -ForegroundColor Red
	Write-Host $_.InvocationInfo.PositionMessage -ForegroundColor DarkGray
	exit 1
}

if ($Command -eq 'Install') {
	Install-Missing
}
if ($Command -in 'Check', 'Install') {
	Show-Computer
}

$Missing = @(Get-Missing)
if ($Missing) {
	Write-Host "`nНе хватает: $($Missing -join ', ')." -ForegroundColor Yellow
	if ($Command -ne 'Install' -and ($Missing.Count -gt 1 -or (Get-ProjectEngine) -or -not (Get-Launcher))) {
		Write-Host "Всё, кроме движка, ставит команда от имени администратора: $Self Install"
	}
	if (-not (Get-ProjectEngine)) {
		Write-Host "Движок ставится вручную: Epic Games Launcher, вход в учётную запись Epic, Unreal Engine, Library, «+», $EngineVersion, Install. В Options нужен Engine Source."
	}
	exit 2
}

switch ($Command) {
	'Test' {
		$Engine = Get-ProjectEngine
		Invoke-Build $Engine.Path
		Invoke-SliceTest $Engine.Path
	}
	'Play' {
		$Engine = Get-ProjectEngine
		Invoke-Build $Engine.Path
		Start-Process (Join-Path $Engine.Path 'Engine\Binaries\Win64\UnrealEditor.exe') "`"$Project`" -game"
	}
	default {
		Write-Host "`nВсё готово.`nСборка и автотест: $Self Test`nИгра: $Self Play"
	}
}
exit 0
