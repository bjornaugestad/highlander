# Read gcov -bc annotations for production C files in the C locale.
function percent(hit, total) {
    return total ? sprintf("%.2f%%", 100 * hit / total) : "-"
}

function report(i) {
    printf "%-22s %10s %10s %10s\n", name[i], percent(executed[i], lines[i]),
        percent(called[i], functions[i]), percent(taken[i], branches[i])
}

FNR == 1 {
    name[++n] = FILENAME
    sub(/\.gcov$/, "", name[n])
}

/^ *[0-9]+\*?:/ { lines[n]++; executed[n]++ }
/^ *(#####|=====):/ { lines[n]++ }
/^function / { functions[n]++; called[n] += ($4 > 0) }
/^branch / { branches[n]++; taken[n] += ($3 == "taken" && $4 > 0) }

END {
    printf "%-22s %10s %10s %10s\n", "Source", "Lines", "Functions", "Branches"
    name[0] = "Total"
    for (i = 1; i <= n; i++) {
        report(i)
        lines[0] += lines[i]
        executed[0] += executed[i]
        functions[0] += functions[i]
        called[0] += called[i]
        branches[0] += branches[i]
        taken[0] += taken[i]
    }

    report(0)
}
