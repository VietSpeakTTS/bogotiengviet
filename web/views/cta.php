<?php
$d = download_info();
$dlHref = $d['exists'] ? $d['url'] . '?l=' . lang() : url(page_path(lang(), 'download'));
?>
<section class="block start">
  <div class="wrap narrow center">
    <h2 class="big"><?= e(t('start_title')) ?></h2>
    <p class="lead"><?= e(t('start_sub')) ?></p>
    <div class="cta">
      <a class="btn btn-primary btn-lg" href="<?= e($dlHref) ?>"><?= icon('download') ?><?= e(t('cta_download')) ?></a>
      <a class="btn btn-ghost btn-lg" href="<?= e(url(page_path(lang(), 'install'))) ?>"><?= e(t('start_install')) ?></a>
    </div>
  </div>
</section>
