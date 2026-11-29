# Test host for E2E: a WinForms window with one single-line TextBox (like mRemoteNG's Hostname/IP field).
Add-Type -AssemblyName System.Windows.Forms
[System.Windows.Forms.Application]::EnableVisualStyles()
$f = New-Object System.Windows.Forms.Form
$f.Text = 'BGTV WinForms TextBox'
$f.Width = 700; $f.Height = 200
$t = New-Object System.Windows.Forms.TextBox
$t.Left = 10; $t.Top = 10; $t.Width = 660
$t.Font = New-Object System.Drawing.Font('Consolas', 12)
$f.Controls.Add($t)
# Second field: clicking it moves focus away from the first one (like another row in a property grid).
$t2 = New-Object System.Windows.Forms.TextBox
$t2.Left = 10; $t2.Top = 70; $t2.Width = 660
$t2.Font = $t.Font
$f.Controls.Add($t2)
$f.Add_Shown({ $t.Focus() })
[System.Windows.Forms.Application]::Run($f)
