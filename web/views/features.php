<?php
$L = lang();
$images = [
    'bo-go' => 'typing', 'go-tat' => 'macros', 'tap-go' => 'learn-style', 'theo-ung-dung' => 'apps',
    'giong-noi' => 'settings-speech', 'chup-man-hinh' => 'capture', 'tien-ich' => 'settings-convert',
];
$features = db_sections($L, 'features');
?>
<section class="page-head">
  <div class="wrap narrow center">
    <h1><?= e(t('features_title')) ?></h1>
    <p class="lead"><?= e(t('features_sub')) ?></p>
  </div>
</section>

<div class="wrap feature-list">
  <?php foreach ($features as $i => $f): $img = $images[$f['slug']] ?? null; ?>
    <section class="feature<?= $img ? '' : ' no-media' ?><?= $i % 2 ? ' flip' : '' ?>" id="<?= e($f['slug']) ?>">
      <div class="feature-text">
        <span class="card-ico"><?= icon($f['icon']) ?></span>
        <h2><?= e($f['title']) ?></h2>
        <p class="feature-sum"><?= e($f['summary']) ?></p>
        <div class="prose"><?= fill($f['body'], $L) ?></div>
      </div>
      <?php if ($img): $size = $img === 'capture' ? [1540, 650] : [1300, 875]; ?>
        <figure class="feature-media">
          <img src="<?= e(url("assets/img/app/$img.png")) ?>" width="<?= $size[0] ?>" height="<?= $size[1] ?>" loading="lazy" alt="<?= e($f['title']) ?>">
        </figure>
      <?php endif; ?>
    </section>
  <?php endforeach; ?>
</div>

<?php require __DIR__ . '/cta.php'; ?>
