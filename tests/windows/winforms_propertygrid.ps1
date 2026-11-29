# Test host for E2E: a WinForms PropertyGrid with a Hostname property (like mRemoteNG's Config panel)
# and a TextBox below it. Every committed Hostname value is appended to the log file (arg 1).
param([string]$Log = "$env:TEMP\bgtv_pg.txt")
Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @'
public class Conn {
    private string host = "";
    public string Hostname { get { return host; } set { host = value; } }
    public int Port { get; set; }
}
'@
[System.Windows.Forms.Application]::EnableVisualStyles()
Set-Content -Path $Log -Value '' -Encoding utf8
$f = New-Object System.Windows.Forms.Form
$f.Text = 'BGTV PropertyGrid'
$f.Width = 500; $f.Height = 300
$obj = New-Object Conn
$obj.Port = 3389
$pg = New-Object System.Windows.Forms.PropertyGrid
$pg.Left = 0; $pg.Top = 0; $pg.Width = 480; $pg.Height = 180
$pg.ToolbarVisible = $false; $pg.HelpVisible = $false
$pg.PropertySort = [System.Windows.Forms.PropertySort]::NoSort
$pg.SelectedObject = $obj
$pg.Add_PropertyValueChanged({ param($s, $e) Add-Content -Path $Log -Value ("VALUE=" + $obj.Hostname) -Encoding utf8 })
$f.Controls.Add($pg)
$other = New-Object System.Windows.Forms.TextBox
$other.Left = 10; $other.Top = 200; $other.Width = 460
$f.Controls.Add($other)
$f.Add_Shown({
    $pg.Focus()
    foreach ($gi in $pg.SelectedGridItem.Parent.GridItems) { if ($gi.Label -eq 'Hostname') { $pg.SelectedGridItem = $gi } }
})
[System.Windows.Forms.Application]::Run($f)
