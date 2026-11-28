<?php
$std = [1300, 875];
$docPage = 'guide';
$docTitle = t('guide_title');
$docSub = t('guide_sub');
$docImages = [
    'telex-vni'     => ['typing.png', ...$std],
    'go-tat'        => ['macros.png', ...$std],
    'tap-go'        => ['learn-style.png', ...$std],
    'theo-ung-dung' => ['apps.png', ...$std],
    'giong-noi'     => ['settings-speech.png', ...$std],
    'chup-man-hinh' => ['capture.png', 1540, 650],
    'tien-ich'      => ['settings-convert.png', ...$std],
    'cai-dat'       => ['settings.png', ...$std],
];
require __DIR__ . '/doc.php';
