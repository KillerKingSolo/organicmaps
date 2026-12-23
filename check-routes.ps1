# Builds all routes of a CSV file, one process per map, and writes the lanes of every turn.
# Example: .\check-routes.ps1 -Viewer C:\build\lane-viewer.exe -Repo C:\organicmaps -Maps C:\maps\261110 -Routes routes-600.csv -Out out
param([Parameter(Mandatory)]$Viewer, [Parameter(Mandatory)]$Repo, [Parameter(Mandatory)]$Maps, $Routes = 'routes-600.csv', $Out = 'out')
$ErrorActionPreference = 'Stop'
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$Repo = (Resolve-Path $Repo).Path; $Maps = (Resolve-Path $Maps).Path
$runs = foreach ($group in Import-Csv $Routes | Group-Object map) {
  $dir = Join-Path $Out $group.Name; $link = Join-Path $dir (Split-Path $Maps -Leaf)
  New-Item -ItemType Directory -Force $dir | Out-Null
  # The viewer looks for maps in a folder of its user data, named by their version.
  if (-not (Test-Path $link)) { New-Item -ItemType Junction -Path $link -Target $Maps | Out-Null }
  $group.Group | Export-Csv (Join-Path $dir 'routes.csv') -UseQuotes AsNeeded
  $options = "--resources=$Repo/data/", "--user-data=$dir/", "--routes=$dir/routes.csv", '--images=none', '--check'
  Start-Process $Viewer ($options | ForEach-Object { "`"$($_ -replace '\\', '/')`"" }) -PassThru -RedirectStandardOutput "$Out\$($group.Name).txt" -RedirectStandardError "$Out\$($group.Name).log"
}
$runs | Wait-Process
Get-ChildItem $Out -Filter *.txt | ForEach-Object { '{0}: {1} routes, {2} turns with lanes' -f $_.BaseName, (Select-String '^route ' $_).Count, (Select-String '^turn ' $_).Count }
