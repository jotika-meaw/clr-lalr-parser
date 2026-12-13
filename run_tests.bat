@echo off
setlocal EnableDelayedExpansion
rem Runs every test in tests\ and checks the expected lines in the output.
cd /d "%~dp0"
if not exist clr_lalr.exe call build.bat
set PASS=0
set FAIL=0

rem ---- lab demo and textbook grammars
call :check demo.txt          "Merging: I3+I6 = I36, I4+I7 = I47, I8+I9 = I89 -> 7 states"
call :check demo.txt          "Result: the string is ACCEPTED"
call :check expr.txt          "CLR(1) = 22 states, LALR(1) = 12 states"
call :check slr_fail.txt      "CLR(1) = 14 states, LALR(1) = 10 states"
call :check eps.txt           "Result: the string is ACCEPTED"
call :check hash_eps.txt      "A -> #"
call :check no_spaces.txt     "Result: the string is ACCEPTED"
call :check lowercase.txt     "expr -> expr + term"
call :check user_eps.txt      "Decision: CLR(1) (no conflict)"

rem ---- checklist tests
call :check eps_empty.txt     "r2: S -> #"
call :check eps_empty.txt     "Result: the string is ACCEPTED"
call :check eps_empty.txt     "Result: the string is REJECTED"
call :check invalid_input.txt "Error: 'x' is not a terminal of the grammar"
call :check invalid_input.txt "Result: the string is REJECTED"
call :check nested_parens.txt "Result: the string is ACCEPTED"
call :check nested_parens.txt "Result: the string is REJECTED"
call :check nullable.txt      "FIRST(S) = { c a b }"
call :check nullable.txt      "FIRST(A) = { a eps }"
call :check multichar.txt     "r3: T -> num"
call :check multichar.txt     "Result: the string is ACCEPTED"
call :check undefined_nt.txt  "Error: A has no production"
call :check duplicate.txt     "Note: duplicate production ignored: S -> B b B a"
call :check ambiguous.txt     "shift/reduce"
call :check ambiguous.txt     "Parsing cannot proceed with a conflict-free table."
call :check not_lalr.txt      "Parsing with the CLR(1) table."
call :check not_lalr.txt      "Result: the string is ACCEPTED"
call :check both_conflict.txt "reduce/reduce"
call :check both_conflict.txt "ERROR: Grammar is not CLR(1) or LALR(1)."

rem ---- second review: conflicts, limits
call :check three_conflict.txt  "r4/r5/r6"
call :check three_conflict.txt  "Decision: NOT CLR(1) - 2 conflict(s)"
call :check merge3_conflict.txt "merging made 2 conflict(s)"
call :check step_limit.txt      "Error: step limit (1000) reached"
call :check step_limit.txt      "Result: parsing stopped"
call :check too_many_lines.txt  "Error: too many grammar lines (max 50)"
call :check long_line.txt       "Error: line too long (max 298 characters)"

echo.
echo %PASS% passed, %FAIL% failed
exit /b

:check
set "MSG=%~2"
.\clr_lalr.exe < "tests\%~1" > "%TEMP%\clr_test_out.txt"
findstr /L /C:%2 "%TEMP%\clr_test_out.txt" >nul
if errorlevel 1 goto :failed
echo PASS  %~1  !MSG!
set /a PASS+=1
exit /b
:failed
echo FAIL  %~1  expected: !MSG!
set /a FAIL+=1
exit /b
