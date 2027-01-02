# What is in the windows of a process, as screen readers see it. For the tests beside this file, in
# Windows PowerShell, because the newer one doesn't come with this.
param(
    [int]$Of,
    # names: everything that has one. place: where the element named $Name is, after it has been
    # scrolled to. enabled: whether it can be used.
    [ValidateSet('names', 'place', 'enabled')][string]$Do = 'names',
    [string]$Name,
    # Button, ComboBox, ListItem...
    [string]$Type
)
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$automation = [Windows.Automation.AutomationElement]
$everything = [Windows.Automation.Condition]::TrueCondition
$windows = $automation::RootElement.FindAll('Children', (New-Object Windows.Automation.PropertyCondition $automation::ProcessIdProperty, $Of))
foreach ($window in $windows)
{
    if ($Do -eq 'names')
    {
        $window.Current.Name
        foreach ($element in $window.FindAll('Descendants', $everything)) { $element.Current.Name }
        continue
    }
    foreach ($element in $window.FindAll('Descendants', (New-Object Windows.Automation.PropertyCondition $automation::NameProperty, $Name)))
    {
        if ($Type -and $element.Current.ControlType.ProgrammaticName -ne "ControlType.$Type") { continue }
        if ($Do -eq 'enabled') { $element.Current.IsEnabled; exit }
        $pattern = $null
        if ($element.TryGetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern, [ref]$pattern)) { $pattern.ScrollIntoView(); Start-Sleep -Milliseconds 400 }
        $rect = $element.Current.BoundingRectangle
        if ($rect.IsEmpty -or $element.Current.IsOffscreen) { continue }
        '{0} {1}' -f [int]($rect.X + $rect.Width / 2), [int]($rect.Y + $rect.Height / 2)
        exit
    }
}
