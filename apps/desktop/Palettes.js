.pragma library

const themes = {
    slate: {
        canvas: "#0b111d", surface: "#111b2b", field: "#0c1523", header: "#0e1726",
        line: "#263449", strongLine: "#586f8a", ink: "#eef4ff", muted: "#a4b3c9",
        accent: "#58e1ae", secondary: "#a8c9ff", danger: "#ff9da9",
        warning: "#f7cc89", primaryInk: "#0c2a24",
        primaryPressed: "#38bd90", primaryHover: "#7aecbf",
        pressed: "#192b42", hover: "#1d2a3d", selected: "#213047", menu: "#152136",
        toggleOff: "#35465e", toggleKnob: "#eff5ff",
        ready: "#132c2a", caution: "#35291f", neutral: "#1d2b40", stage: "#09111e"
    },
    midnight: {
        canvas: "#090a0e", surface: "#14151b", field: "#0e0f14", header: "#101117",
        line: "#31333e", strongLine: "#696b80", ink: "#f3f2f9", muted: "#b3b3c6",
        accent: "#a7c8ff", secondary: "#d4bfff", danger: "#ffa8ae",
        warning: "#ffd19a", primaryInk: "#111e33",
        primaryPressed: "#8cb3f3", primaryHover: "#bfd7ff",
        pressed: "#252937", hover: "#1e212d", selected: "#272d3c", menu: "#1b1d27",
        toggleOff: "#424654", toggleKnob: "#f0eff7",
        ready: "#222e43", caution: "#3b2d20", neutral: "#262935", stage: "#0b0c11"
    },
    light: {
        canvas: "#eef3f8", surface: "#ffffff", field: "#f7f9fc", header: "#ffffff",
        line: "#c9d4e1", strongLine: "#71829a", ink: "#14243b", muted: "#51627a",
        accent: "#00664f", secondary: "#234d83", danger: "#9a2841",
        warning: "#814608", primaryInk: "#ffffff",
        primaryPressed: "#004f3e", primaryHover: "#075843",
        pressed: "#dce6f0", hover: "#edf2f8", selected: "#e4edf5", menu: "#ffffff",
        toggleOff: "#748399", toggleKnob: "#ffffff",
        ready: "#e1f4ea", caution: "#fcecd8", neutral: "#e5edf6", stage: "#e8eff6"
    },
    warm: {
        canvas: "#f3eee6", surface: "#fffaf2", field: "#f9f2e8", header: "#fffaf2",
        line: "#d7c9b6", strongLine: "#897661", ink: "#332717", muted: "#655443",
        accent: "#82442c", secondary: "#705217", danger: "#982e3b",
        warning: "#794618", primaryInk: "#ffffff",
        primaryPressed: "#633220", primaryHover: "#703823",
        pressed: "#eee0d1", hover: "#f4e9dc", selected: "#f0e2d3", menu: "#fffbf5",
        toggleOff: "#8e7d6d", toggleKnob: "#ffffff",
        ready: "#f5e5dc", caution: "#f8ead0", neutral: "#f1e7db", stage: "#f0e7db"
    }
}

function get(name) { return themes[name] || themes.slate }

function action(colors, tone) {
    if (tone === "primary") {
        return { ink: colors.primaryInk, fill: colors.accent,
                 hover: colors.primaryHover, pressed: colors.primaryPressed, border: colors.accent }
    }
    if (tone === "plain") {
        return { ink: colors.ink, fill: "transparent",
                 hover: colors.hover, pressed: colors.pressed, border: "transparent" }
    }
    if (tone === "neutral") {
        return { ink: colors.ink, fill: colors.surface,
                 hover: colors.hover, pressed: colors.pressed, border: colors.line }
    }
    const ink = tone === "danger" ? colors.danger : colors.secondary
    return {
        ink: ink,
        fill: Qt.tint(colors.surface, Qt.alpha(ink, 0.10)),
        hover: Qt.tint(colors.surface, Qt.alpha(ink, 0.17)),
        pressed: Qt.tint(colors.surface, Qt.alpha(ink, 0.22)),
        border: Qt.tint(colors.line, Qt.alpha(ink, 0.36))
    }
}
