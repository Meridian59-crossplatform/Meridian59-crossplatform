/*
 * dialog_template.cpp:  Dialog templates: reading a DLGTEMPLATE or DLGTEMPLATEEX,
 *   from a resource or from memory.
 */

#include "domain/user32/dialog.h"

#include <cstdint>
#include <cstring>

namespace w32 {

namespace {

// Reads a template; end is nullptr when its size isn't known (the *Indirect
// functions).  Fails rather than reading past a known end.
class Reader
{
public:
   Reader(const BYTE *p, const BYTE *end) : p_(p), end_(end) {}

   bool Ok() const { return ok_; }
   const BYTE *Pos() const { return p_; }

   bool Need(size_t n)
   {
      if (end_ && (size_t) (end_ - p_) < n)
         ok_ = false;
      return ok_;
   }
   WORD Word()
   {
      WORD v = 0;
      if (Need(2))
         memcpy(&v, p_, 2), p_ += 2;
      return v;
   }
   DWORD Dword()
   {
      DWORD v = 0;
      if (Need(4))
         memcpy(&v, p_, 4), p_ += 4;
      return v;
   }
   BYTE Byte()
   {
      BYTE v = 0;
      if (Need(1))
         v = *p_++;
      return v;
   }
   void Skip(size_t n)
   {
      if (Need(n))
         p_ += n;
   }
   // Items are DWORD-aligned in memory, as Windows reads them.
   void Align()
   {
      const BYTE *a = (const BYTE *) (((uintptr_t) p_ + 3) & ~(uintptr_t) 3);
      Skip(a - p_);
   }
   // A NUL-terminated UTF-16 string, in the ANSI code page.
   std::string String()
   {
      std::u16string s;
      for (;;)
      {
         WORD c = Word();
         if (!ok_ || c == 0)
            break;
         s += (char16_t) c;
      }
      if (s.empty())
         return std::string();
      int n = WideCharToMultiByte(CP_ACP, 0, (LPCWSTR) s.data(), (int) s.size(), nullptr, 0, nullptr, nullptr);
      std::string out(n, '\0');
      WideCharToMultiByte(CP_ACP, 0, (LPCWSTR) s.data(), (int) s.size(), out.data(), n, nullptr, nullptr);
      return out;
   }
   // sz_Or_Ord: 0x0000 none, 0xFFFF then an ordinal, else a string.
   void StringOrOrdinal(std::string *s, WORD *ordinal, bool *is_ordinal = nullptr)
   {
      s->clear();
      *ordinal = 0;
      if (is_ordinal)
         *is_ordinal = false;
      if (!Need(2))
         return;
      WORD first;
      memcpy(&first, p_, 2);
      if (first == 0)
         p_ += 2;
      else if (first == 0xFFFF)
      {
         p_ += 2;
         *ordinal = Word();
         if (is_ordinal)
            *is_ordinal = true;
      }
      else
         *s = String();
   }

private:
   const BYTE *p_, *end_;
   bool ok_ = true;
};

const char *PredefinedClass(WORD atom)
{
   switch (atom)
   {
   case 0x0080: return "Button";
   case 0x0081: return "Edit";
   case 0x0082: return "Static";
   case 0x0083: return "ListBox";
   case 0x0084: return "ScrollBar";
   case 0x0085: return "ComboBox";
   default:     break;
   }
   return nullptr;
}

}  // namespace

bool ParseTemplate(const void *data, const BYTE *end, DialogTemplate *t)
{
   if (data == nullptr)
      return false;
   Reader r((const BYTE *) data, end);
   WORD version = 0, signature = 0;
   if (r.Need(4))
   {
      memcpy(&version, data, 2);
      memcpy(&signature, (const BYTE *) data + 2, 2);
   }
   t->ex = version == 1 && signature == 0xFFFF;
   if (t->ex)
   {
      r.Skip(4);
      t->help = r.Dword();
      t->exstyle = r.Dword();
      t->style = r.Dword();
   }
   else
   {
      t->style = r.Dword();
      t->exstyle = r.Dword();
   }
   WORD count = r.Word();
   t->x = (short) r.Word();
   t->y = (short) r.Word();
   t->cx = (short) r.Word();
   t->cy = (short) r.Word();
   r.StringOrOrdinal(&t->menu, &t->menu_ordinal);
   r.StringOrOrdinal(&t->cls, &t->cls_atom);
   t->title = r.String();
   if (t->style & DS_SETFONT)
   {
      t->point_size = r.Word();
      if (t->ex)
      {
         t->weight = r.Word();
         t->italic = r.Byte();
         t->charset = r.Byte();
      }
      t->face = r.String();
   }
   if (!r.Ok())
      return false;

   t->items.resize(count);
   for (ItemTemplate &it : t->items)
   {
      r.Align();
      if (t->ex)
      {
         it.help = r.Dword();
         it.exstyle = r.Dword();
         it.style = r.Dword();
      }
      else
      {
         it.style = r.Dword();
         it.exstyle = r.Dword();
      }
      it.x = (short) r.Word();
      it.y = (short) r.Word();
      it.cx = (short) r.Word();
      it.cy = (short) r.Word();
      it.id = t->ex ? r.Dword() : r.Word();
      r.StringOrOrdinal(&it.cls, &it.cls_atom);
      if (it.cls.empty())
         if (const char *name = PredefinedClass(it.cls_atom))
            it.cls = name, it.cls_atom = 0;
      r.StringOrOrdinal(&it.title, &it.title_ordinal, &it.title_is_ordinal);
      const BYTE *size_word = r.Pos();
      WORD extra = r.Word();
      if (extra)
      {
         it.data = size_word;
         r.Skip(extra);
      }
      if (!r.Ok())
         return false;
   }
   return true;
}

}  // namespace w32
