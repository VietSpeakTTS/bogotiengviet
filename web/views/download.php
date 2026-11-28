<section class="page-head">
  <div class="wrap narrow center">
    <h1><?= e(t('download_title')) ?></h1>
    <p class="lead"><?= e(t('download_sub')) ?></p>
  </div>
</section>
<div class="wrap narrow">
  <?php require __DIR__ . '/download_card.php'; ?>
  <p class="center next-step">
    <?= e(t('download_next')) ?>
    <a class="link-arrow" href="<?= e(url(page_path(lang(), 'install'))) ?>"><?= e(t('nav_install')) ?><?= icon('arrow') ?></a>
  </p>
</div>
