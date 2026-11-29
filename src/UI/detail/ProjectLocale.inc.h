// Included in View.cpp after View::Impl is complete.
bool View::applyProjectLocale(const ProjectLocaleDesc *locale) {
  auto &s=*impl_;
  if(!s.project)return false;
  if(locale){
    if(!locale->id||!*locale->id||(locale->count&&!locale->strings))return false;
    for(size_t i=0;i<locale->count;++i){
      const auto &row=locale->strings[i];
      if(!row.source||!*row.source||!row.translation||
         (i&&std::strcmp(locale->strings[i-1].source,row.source)>=0))return false;
    }
  }
  s.pendingProjectLocale=locale;
  s.projectLocalePending=s.projectLocale!=locale;
  applyPendingProjectLocale();
  return true;
}

const ProjectLocaleDesc *View::selectedProjectLocale() const {
  const auto &s=*impl_;
  return s.projectLocalePending?s.pendingProjectLocale:s.projectLocale;
}

void View::setProjectLocaleLoader(ProjectLocaleLoader loader, void *context) {
  impl_->projectLocaleLoader=loader;
  impl_->projectLocaleLoaderContext=context;
}

bool View::loadProjectLocale(const char *id,size_t bytes,uint32_t checksum) {
  auto &s=*impl_;
  if(!s.project||!id||!*id||!bytes||!s.projectLocaleLoader)return false;
  const auto *locale=s.projectLocaleLoader(s.projectLocaleLoaderContext,id,bytes,checksum);
  return locale&&locale->id&&!std::strcmp(locale->id,id)&&applyProjectLocale(locale);
}

const char *View::localizedText(const char *source) const {
  return impl_->localizedText(source);
}

void View::applyPendingProjectLocale() {
  auto &s=*impl_;
  if(!s.projectLocalePending||s.processing||s.down||s.keyboardPointer||s.systemChromeDragging||
     s.refresh->busy()||s.pendingNavigation||s.transition.active||
     s.backAnimation.active||s.groupMotion.active||s.updateDepth)return;
#if NICE_GFX_P4_NATIVE_PRESENTATION_PIPELINE
  if(!s.nativePipelineConfigurationReady())return;
#endif
  s.projectLocale=s.pendingProjectLocale;
  s.projectLocalePending=false;
  s.releaseSnapshot();
  s.releaseColdFadeSurface();
  for(uint16_t i=0;i<s.project->count;++i)s.clearSurfacePage(&s.project->pages[i]);
#if NICE_GFX_UI_RETAINED_PAGER
  s.pagerCache.page=nullptr;
  s.pagerCache.ready=0;
  s.pagerCache.inspected=false;
#endif
  ++s.surfaceMutationEpoch;
  s.clearFrameGeometryMemo();
#if NICE_GFX_UI_TEXT_LAYOUT_MEMO
  s.clearTextLayoutMemo();
#endif
  s.frameSourceOwner=nextFrameSourceOwner();
  for(auto &entry:s.pageTextOverrides)entry.text.localize(s.projectLocale);
  for(auto &page:s.pages)for(auto &value:page)if(value.kind!=Kind::InputField)value.text.localize(s.projectLocale);
  s.refresh->invalidateAll();
}
