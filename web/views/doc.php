<?php
/** Shared layout for long documents (guide, install): sticky table of contents + sections. */
/** @var string $docPage  @var string $docTitle  @var string $docSub  @var array $docImages */
$L = lang();
$sections = db_sections($L, $docPage);
?>
<section class="page-head">
  <div class="wrap narrow center">
    <h1><?= e($docTitle) ?></h1>
    <p class="lead"><?= e($docSub) ?></p>
  </div>
</section>

<div class="wrap doc">
  <nav class="toc" aria-label="<?= e(t('toc')) ?>">
    <p class="toc-title"><?= e(t('toc')) ?></p>
    <ol>
      <?php foreach ($sections as $s): ?>
        <li><a href="#<?= e($s['slug']) ?>"><?= e($s['title']) ?></a></li>
      <?php endforeach; ?>
    </ol>
  </nav>
  <article class="doc-body">
    <?php if (!empty($docTop)) echo $docTop; ?>
    <?php foreach ($sections as $s): $img = $docImages[$s['slug']] ?? null; ?>
      <section id="<?= e($s['slug']) ?>" class="doc-section">
        <h2><a class="anchor" href="#<?= e($s['slug']) ?>" aria-hidden="true">#</a><?= e($s['title']) ?></h2>
        <div class="prose"><?= fill($s['body'], $L) ?></div>
        <?php if ($img): [$file, $w, $h] = $img; ?>
          <figure class="doc-figure">
            <img src="<?= e(url("assets/img/app/$file")) ?>" width="<?= $w ?>" height="<?= $h ?>" loading="lazy" alt="<?= e($s['title']) ?>">
          </figure>
        <?php endif; ?>
      </section>
    <?php endforeach; ?>
    <p class="back-top"><a href="#main"><?= e(t('back_top')) ?> ↑</a></p>
  </article>
</div>
