<?php
// Site configuration. Product identity mirrors resources/app_info.h of the desktop app.
return [
    'product_name'  => 'Én Key - Bộ gõ tiếng Việt',
    'brand'         => 'Én Key',
    'slogan'        => 'Type smarter. Work faster.',
    'developer'     => 'ÉN',
    'provider'      => 'ENXanh Labs',
    'copyright'     => 'Copyright © 2026 ENXanh Labs. All rights reserved.',
    'version'       => '1.0.0',
    'site_url'      => 'https://bogotiengviet.com',   // canonical origin, no trailing slash
    'site_name'     => 'bogotiengviet.com',
    'color'         => '#C8102E',
    'download_file' => 'EnKey-Setup-1.0.0-x64.exe',     // placed in web/downloads/
    'source_url'    => 'https://github.com/VietSpeakTTS/bogotiengviet',
    'source_zip'    => 'https://github.com/VietSpeakTTS/bogotiengviet/archive/refs/heads/main.zip',
    'default_lang'  => 'vi',
    // Order shown in the language menu. hreflang = value used in <html lang> and alternate links.
    'langs' => [
        'vi' => ['hreflang' => 'vi'],
        'en' => ['hreflang' => 'en'],
        'zh' => ['hreflang' => 'zh-Hans'],
        'es' => ['hreflang' => 'es'],
        'fr' => ['hreflang' => 'fr'],
        'de' => ['hreflang' => 'de'],
        'pt' => ['hreflang' => 'pt-BR'],
        'ru' => ['hreflang' => 'ru'],
        'ja' => ['hreflang' => 'ja'],
        'ko' => ['hreflang' => 'ko'],
        'id' => ['hreflang' => 'id'],
    ],
    'pages' => ['home', 'features', 'guide', 'install', 'faq', 'download'],
];
