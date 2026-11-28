<?php
// Inline stroke icons (24x24 grid), matching the line style of the desktop app.

function icon(string $name, string $class = 'ico'): string
{
    static $p = [
        'keyboard' => '<rect x="2.5" y="6" width="19" height="12" rx="2"/><path d="M6 10h.01M9 10h.01M12 10h.01M15 10h.01M18 10h.01M7 14h10"/>',
        'spell'    => '<path d="M4 18 8.5 6h1L14 18M5.6 14h6.8"/><path d="m15 15 2.5 2.5L21 12"/>',
        'caps'     => '<path d="M3 18 7 6l4 12M4.3 14h5.4"/><path d="M14 6h3.5a3 3 0 0 1 0 6H14zm0 6h4a3 3 0 0 1 0 6h-4z"/>',
        'macro'    => '<rect x="5" y="3" width="14" height="18" rx="2"/><path d="M9 8h6M9 12h6M9 16h3"/>',
        'learn'    => '<path d="m2 9 10-5 10 5-10 5z"/><path d="M6 11v5c3 2.5 9 2.5 12 0v-5"/>',
        'apps'     => '<rect x="3.5" y="3.5" width="7" height="7" rx="1.5"/><rect x="13.5" y="3.5" width="7" height="7" rx="1.5"/><rect x="3.5" y="13.5" width="7" height="7" rx="1.5"/><rect x="13.5" y="13.5" width="7" height="7" rx="1.5"/>',
        'speech'   => '<path d="M4 9.5h3l5-4v13l-5-4H4z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a7.5 7.5 0 0 1 0 11"/>',
        'camera'   => '<path d="M4 8h3l1.5-2.5h7L17 8h3v11H4z"/><circle cx="12" cy="13" r="3.5"/>',
        'tools'    => '<path d="M14.5 6.5a4 4 0 0 0 5 5L12 19a2.1 2.1 0 0 1-3-3z"/><path d="M5 3 3 5l3 3h2V6z"/>',
        'home'     => '<path d="M3.5 11 12 4l8.5 7"/><path d="M6 9.5V20h12V9.5"/>',
        'download' => '<path d="M12 4v11m-4.5-4.5L12 15l4.5-4.5M5 19h14"/>',
        'shield'   => '<path d="M12 3 5 6v5c0 4.5 3 8 7 10 4-2 7-5.5 7-10V6z"/><path d="m9 12 2 2 4-4"/>',
        'globe'    => '<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3c2.5 2.7 3.6 5.7 3.6 9s-1.1 6.3-3.6 9c-2.5-2.7-3.6-5.7-3.6-9S9.5 5.7 12 3z"/>',
        'chevron'  => '<path d="m6 9 6 6 6-6"/>',
        'menu'     => '<path d="M4 7h16M4 12h16M4 17h16"/>',
        'check'    => '<path d="m5 12.5 4.5 4.5L19 7.5"/>',
        'code'     => '<path d="m8 7-5 5 5 5M16 7l5 5-5 5M13.5 4l-3 16"/>',
        'arrow'    =>'<path d="M5 12h14m-5-5 5 5-5 5"/>',
        // screenshot toolbar
        'pen'      => '<path d="m4 20 1-4L16 5l3 3L8 19z"/>',
        'arrow-ne' => '<path d="M6 18 18 6m-8 0h8v8"/>',
        'rect'     => '<rect x="4.5" y="6" width="15" height="12" rx="1"/>',
        'ellipse'  => '<ellipse cx="12" cy="12" rx="8" ry="6"/>',
        'text'     => '<path d="M6 6h12M12 6v13"/>',
        'marker'   => '<path d="m9 15 6-10 3 2-6 10z"/><path d="M5 20h8"/>',
        'mosaic'   => '<path d="M5 5h4v4H5zm10 0h4v4h-4zM10 10h4v4h-4zM5 15h4v4H5zm10 0h4v4h-4z"/>',
        'undo'     => '<path d="M9 7 5 11l4 4"/><path d="M5 11h9a5 5 0 0 1 0 10h-2"/>',
        'ruler'    => '<path d="m3 16 13-13 5 5L8 21z"/><path d="m7 12 2 2m1-5 2 2m1-5 2 2"/>',
        'zoom'     => '<circle cx="11" cy="11" r="6"/><path d="m20 20-4.5-4.5M11 8.5v5M8.5 11h5"/>',
        'picker'   => '<path d="m14 4 6 6-2 2-6-6zM12 6l-8 8v4h4l8-8"/>',
        'pin'      => '<path d="M9 4h6l-1 5 3 3H7l3-3zM12 15v6"/>',
        'copy'     => '<rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V5a1 1 0 0 0-1-1H5a1 1 0 0 0-1 1v10a1 1 0 0 0 1 1h3"/>',
        'save'     => '<path d="M5 4h11l3 3v13H5z"/><path d="M8 4v5h7V4M8 20v-6h8v6"/>',
        'close'    => '<path d="m6 6 12 12M18 6 6 18"/>',
    ];
    $d = $p[$name] ?? $p['keyboard'];
    return '<svg class="' . e($class) . '" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' . $d . '</svg>';
}

function logo_mark(string $class = 'logo-mark'): string
{
    return '<svg class="' . e($class) . '" viewBox="0 0 48 48" aria-hidden="true"><rect width="48" height="48" rx="11" fill="#C8102E"/>'
        . '<rect x="10" y="15" width="28" height="18" rx="3" fill="none" stroke="#fff" stroke-width="2.6"/>'
        . '<path d="M15 21h.01M20 21h.01M25 21h.01M30 21h.01M33 21h.01M17 27h14" stroke="#fff" stroke-width="2.6" stroke-linecap="round"/></svg>';
}
