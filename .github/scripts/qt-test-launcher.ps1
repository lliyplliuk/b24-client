# CTest launcher shared by the Windows and Linux CI jobs: mirrors Qt test output into BX_QTTEST_LOG_DIR.
$test = $args[0]
$testArgs = @($args | Select-Object -Skip 1)
$name = [IO.Path]::GetFileNameWithoutExtension($test)
if ($testArgs.Count -gt 0) {
    # One binary can be several ctest entries (the deadline of the keyring is its own entry).
    # The arguments name the entry, so the logs of the entries do not overwrite each other.
    $suffix = ($testArgs | ForEach-Object { $_ -replace '[^A-Za-z0-9_-]', '_' }) -join '_'
    $name = "${name}_${suffix}"
}
$log = Join-Path $env:BX_QTTEST_LOG_DIR "$name.txt"
& $test @testArgs -o '-,txt' -o "$log,txt"
exit $LASTEXITCODE
