param($Setup, $Password)

Add-Type -AssemblyName System.Windows.Forms, System.Drawing

function Show-Screen($Name) {
    $bounds = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = [Drawing.Bitmap]::new($bounds.Width, $bounds.Height)
    [Drawing.Graphics]::FromImage($image).CopyFromScreen($bounds.Location, [Drawing.Point]::Empty, $bounds.Size)
    $stream = [IO.MemoryStream]::new()
    $image.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
    "##[group]Screen $Name"
    [Convert]::ToBase64String($stream.ToArray()) -split '(?<=\G.{1000})'
    "##[endgroup]"
}

$folder = "$env:APPDATA\VisualGram"
$install = Start-Process $Setup -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/PASSWORD=$Password" -Wait -PassThru
"Setup exit code: $($install.ExitCode)"
if ($install.ExitCode) { exit $install.ExitCode }
Get-ChildItem $folder -Recurse -File | Select-Object Length, FullName | Format-Table -AutoSize

(New-Object -ComObject Shell.Application).MinimizeAll()
Start-Sleep 2
$app = Start-Process "$folder\VisualGram.exe" -PassThru
Start-Sleep 25
Show-Screen 'start'
[Windows.Forms.SendKeys]::SendWait('^%k')
Start-Sleep 3
Show-Screen 'keys'

$app.Refresh()
if ($app.HasExited) {
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; ProviderName = 'Application Error' } -ErrorAction SilentlyContinue | Select-Object -First 3 -ExpandProperty Message
    "::error::The application closed with code $($app.ExitCode)"
    exit 1
}
"Window: $($app.MainWindowTitle), memory: $([int]($app.WorkingSet64 / 1MB)) MB"
Stop-Process $app
