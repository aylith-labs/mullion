# Temporary: what Windows does by itself after a crash, on this runner.
$ErrorActionPreference = 'Continue'
$results = 'C:\results'
[void](New-Item -ItemType Directory -Force $results, C:\probe)
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Crash.cs")
"elevated: $(([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole('Administrators'))"
"EnableLUA: $((Get-ItemProperty HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Policies\System).EnableLUA)"
'WER:'; Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting' | Format-List *
Get-ChildItem 'HKLM:\SOFTWARE\Microsoft\Windows\Windows Error Reporting' | Select-Object -ExpandProperty Name
@'
using System; using System.IO; using System.Runtime.InteropServices; using System.Text; using System.Threading;
static class P {
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern int RegisterApplicationRestart(string line, int flags);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern int GetCurrentPackageFullName(ref int length, StringBuilder name);
  [DllImport("kernel32.dll")] static extern uint GetErrorMode();
  [DllImport("kernel32.dll")] static extern uint SetErrorMode(uint mode);
  static void Main(string[] a) {
    SetErrorMode(GetErrorMode() & ~2u);
    var n = 256; var s = new StringBuilder(256); var r = GetCurrentPackageFullName(ref n, s);
    var hr = RegisterApplicationRestart("--again", 0);
    File.AppendAllText(@"C:\probe\log.txt", DateTime.Now.ToString("HH:mm:ss.fff") + " pid " + System.Diagnostics.Process.GetCurrentProcess().Id + " args [" + string.Join(" ", a) + "] package [" + (r == 0 ? s.ToString() : "") + "] register " + hr.ToString("x8") + " elevated " + new System.Security.Principal.WindowsPrincipal(System.Security.Principal.WindowsIdentity.GetCurrent()).IsInRole("Administrators") + "\r\n");
    Thread.Sleep(a.Length > 0 && a[0] == "--again" ? 10000 : 600000);
  }
}
'@ | Set-Content C:\probe\probe.cs
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /out:C:\probe\probe.exe C:\probe\probe.cs

function Wait-Crash($p, $name) {
    [void]$p.Handle
    Start-Sleep 65
    "${name}: crash $($p.Id) at $(Get-Date -Format HH:mm:ss.fff)"
    [TestCrash]::Crash($p.Id)
    $ended = $p.WaitForExit(60000)
    "${name}: ended $ended at $(Get-Date -Format HH:mm:ss.fff) with $('{0:x8}' -f $p.ExitCode)"
    Start-Sleep 20
    Get-Content C:\probe\log.txt
}
'--- not packaged'
Wait-Crash (Start-Process C:\probe\probe.exe -PassThru) 'plain'

'--- packaged'
reg add HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock /t REG_DWORD /f /v AllowDevelopmentWithoutDevLicense /d 1
[void](New-Item -ItemType Directory -Force C:\probe\package)
Copy-Item C:\probe\probe.exe C:\probe\package
Add-Type -AssemblyName System.Drawing
$b = [Drawing.Bitmap]::new(150, 150); $b.Save('C:\probe\package\logo.png'); $b.Dispose()
@'
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10" xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10" xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities" IgnorableNamespaces="uap rescap">
  <Identity Name="CrashProbe" Publisher="CN=Probe" Version="1.0.0.0" ProcessorArchitecture="x64" />
  <Properties><DisplayName>Crash probe</DisplayName><PublisherDisplayName>Probe</PublisherDisplayName><Logo>logo.png</Logo></Properties>
  <Dependencies><TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0" /></Dependencies>
  <Resources><Resource Language="en-us" /></Resources>
  <Applications><Application Id="App" Executable="probe.exe" EntryPoint="Windows.FullTrustApplication">
    <uap:VisualElements DisplayName="Crash probe" Description="Crash probe" BackgroundColor="transparent" Square150x150Logo="logo.png" Square44x44Logo="logo.png" />
  </Application></Applications>
  <Capabilities><rescap:Capability Name="runFullTrust" /></Capabilities>
</Package>
'@ | Set-Content C:\probe\package\AppxManifest.xml
Add-AppxPackage -Register C:\probe\package\AppxManifest.xml
$family = (Get-AppxPackage CrashProbe).PackageFamilyName
"family $family"
explorer.exe "shell:AppsFolder\$family!App"
Start-Sleep 8
Get-Content C:\probe\log.txt
$p = Get-Process probe -ErrorAction SilentlyContinue | Where-Object Path -like 'C:\probe\package\*' | Select-Object -First 1
if ($p) { Wait-Crash $p 'packaged' } else { 'the packaged one did not start' }

'--- events'
Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1001 } -MaxEvents 6 | ForEach-Object { $_.TimeCreated; $_.ToXml() }
'--- dumps'
Get-ChildItem "$env:LOCALAPPDATA\CrashDumps" -ErrorAction SilentlyContinue
Get-ChildItem 'C:\ProgramData\Microsoft\Windows\WER\ReportArchive', 'C:\ProgramData\Microsoft\Windows\WER\ReportQueue' -ErrorAction SilentlyContinue

'--- Mullion as a package'
Add-AppxPackage -Register C:\payload\test-staged\AppxManifest.xml
Get-AppxPackage WindowsTerminal* | Select-Object Name, InstallLocation
$family = (Get-AppxPackage WindowsTerminalTest).PackageFamilyName
explorer.exe "shell:AppsFolder\$family!App"
Start-Sleep 20
Get-Process mullion -ErrorAction SilentlyContinue | Select-Object Id, Path, MainWindowTitle, MainWindowHandle
Get-Process OpenConsole, cmd, powershell, pwsh -ErrorAction SilentlyContinue | Select-Object Id, Path
Add-Type -AssemblyName System.Windows.Forms
$size = [Windows.Forms.SystemInformation]::VirtualScreen.Size
$image = [Drawing.Bitmap]::new($size.Width, $size.Height)
[Drawing.Graphics]::FromImage($image).CopyFromScreen(0, 0, 0, 0, $size)
$image.Save("$results\packaged.png")
