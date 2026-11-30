# Turns the first Qt test failures from build/qt-test-logs into GitHub error annotations.
Get-ChildItem -LiteralPath build/qt-test-logs -Filter '*.txt' -File | Sort-Object Name |
  Select-String -Pattern '^(FAIL!|QFATAL)\s*:' -Context 0,4 |
  Select-Object -First 10 |
  ForEach-Object {
    $entry = $_
    $details = $entry.Context.PostContext | Where-Object { $_ -match '^\s+\S' }
    $message = (@($entry.Line) + @($details)) -join "`n"
    $escaped = $message.Replace('%', '%25').Replace("`r", '%0D').Replace("`n", '%0A')
    Write-Output "::error::$escaped"
  }
