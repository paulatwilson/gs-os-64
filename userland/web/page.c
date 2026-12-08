/* Part of Beagle, the GS/OS 64 web browser: under the GNU General Public
 * License version 2 (NOTICES.md), as it is built on NetSurf. */
/* NetSurf's HTML tokenizer decodes character references and attributes.
 * A reading view displays paragraphs and gives each anchor a selectable row. */
#include "web.h"
#include <string.h>
#include "tokeniser/tokeniser.h"

struct reader {
    struct web_page *page;
    hubbub_tokeniser *tokenizer;
    char line[256], href[WEB_URL], base[WEB_URL];
    size_t length;
    int columns;
    bool space, heading, hidden, in_head, failed, truncated, has_base;
};

static bool same(hubbub_string s, const char *name)
{
    return s.len == strlen(name) && !memcmp(s.ptr, name, s.len);
}

static hubbub_string attribute(const hubbub_tag *tag, const char *name)
{
    for (uint32_t i = 0; i < tag->n_attributes; ++i)
        if (same(tag->attributes[i].name, name))
            return tag->attributes[i].value;
    return (hubbub_string){0};
}

static void flush(struct reader *r)
{
    if (!r->length)
        return;
    if (r->page->count >= WEB_ROWS - 1) {
        r->truncated = true;
    } else {
        struct web_row *row = &r->page->rows[r->page->count++];
        r->line[r->length] = 0;
        row->text = strdup(r->line);
        row->href = r->href[0] ? strdup(r->href) : NULL;
        row->heading = r->heading;
        if (!row->text || (r->href[0] && !row->href))
            r->failed = true;
    }
    r->length = 0;
    r->columns = 0;
    r->space = false;
}

static void words(struct reader *r, hubbub_string text)
{
    for (size_t i = 0; i < text.len; ++i) {
        unsigned char c = text.ptr[i];
        if (c <= 32 || c == 127) {
            r->space = true;
            continue;
        }
        bool first = (c & 0xc0) != 0x80;
        if (r->length + 2 >= sizeof(r->line) ||
            (first && ((r->columns >= 46 && r->space) || r->columns >= 58 ||
                       r->length + 6 >= sizeof(r->line))))
            flush(r);
        if (r->space && r->length) {
            r->line[r->length++] = ' ';
            ++r->columns;
        }
        r->space = false;
        r->line[r->length++] = (char)c;
        if (first)
            ++r->columns;
    }
}

static hubbub_error token(const hubbub_token *t, void *arg)
{
    struct reader *r = arg;
    if (t->type == HUBBUB_TOKEN_CHARACTER) {
        if (!r->in_head && !r->hidden)
            words(r, t->data.character);
        return HUBBUB_OK;
    }
    bool open = t->type == HUBBUB_TOKEN_START_TAG;
    if (!open && t->type != HUBBUB_TOKEN_END_TAG)
        return HUBBUB_OK;
    const hubbub_tag *tag = &t->data.tag;
    hubbub_string name = tag->name;
    if (same(name, "script") || same(name, "style") || same(name, "title")) {
        r->hidden = open;
        if (open) {
            hubbub_tokeniser_optparams opt = {.content_model.model = HUBBUB_CONTENT_MODEL_CDATA};
            hubbub_tokeniser_setopt(r->tokenizer, HUBBUB_TOKENISER_CONTENT_MODEL, &opt);
        }
        return HUBBUB_OK;
    }
    if (same(name, "head"))
        r->in_head = open;
    if (open && same(name, "body"))
        r->in_head = false;
    bool base = same(name, "base");
    if (base || same(name, "a")) {
        if (!base) {
            flush(r);
            r->href[0] = 0;
        }
        if (!open || (base && r->has_base))
            return HUBBUB_OK;
        hubbub_string ref = attribute(tag, "href");
        if (ref.ptr && ref.len < WEB_URL) {
            char path[WEB_URL];
            memcpy(path, ref.ptr, ref.len);
            path[ref.len] = 0;
            if (base)
                r->has_base = web_resolve(r->base, path, r->base);
            else
                web_resolve(r->base, path, r->href);
        }
    } else if (name.len == 2 && name.ptr[0] == 'h' && name.ptr[1] >= '1' && name.ptr[1] <= '6') {
        flush(r);
        r->heading = open;
    } else if (same(name, "p") || same(name, "div") || same(name, "li") || same(name, "br") ||
               same(name, "tr") || same(name, "section") || same(name, "article")) {
        flush(r);
    } else if (open && same(name, "img") && !r->hidden && !r->in_head) {
        words(r, attribute(tag, "alt"));
    }
    return HUBBUB_OK;
}

bool web_render(struct web_page *p, const char *url, const struct web_response *response)
{
    struct reader r = {.page = p};
    strlcpy(r.base, url, sizeof(r.base));
    if (!strcasecmp(response->type, "text/plain")) {
        const char *s = response->body, *end = s + response->length;
        while (s < end) {
            const char *e = memchr(s, '\n', end - s);
            if (!e)
                e = end;
            words(&r, (hubbub_string){(const uint8_t *)s, (size_t)(e - s)});
            flush(&r);
            if (e == end)
                break;
            s = e + 1;
        }
    } else {
        parserutils_inputstream *stream;
        if (parserutils_inputstream_create("UTF-8", HUBBUB_CHARSET_CONFIDENT, NULL, &stream) !=
            PARSERUTILS_OK)
            return false;
        if (hubbub_tokeniser_create(stream, &r.tokenizer) != HUBBUB_OK)
            r.failed = true;
        else {
            hubbub_tokeniser_optparams opt = {.token_handler = {token, &r}};
            hubbub_tokeniser_setopt(r.tokenizer, HUBBUB_TOKENISER_TOKEN_HANDLER, &opt);
            if (parserutils_inputstream_append(stream, (const uint8_t *)response->body,
                                               response->length) != PARSERUTILS_OK ||
                parserutils_inputstream_append(stream, NULL, 0) != PARSERUTILS_OK ||
                hubbub_tokeniser_run(r.tokenizer) != HUBBUB_OK)
                r.failed = true;
            hubbub_tokeniser_destroy(r.tokenizer);
        }
        parserutils_inputstream_destroy(stream);
        flush(&r);
    }
    if (r.truncated) {
        p->rows[p->count].text = strdup("[Display limit reached]");
        if (!p->rows[p->count++].text)
            r.failed = true;
    }
    return !r.failed;
}

void web_clear(struct web_page *p)
{
    for (int i = 0; i < p->count; ++i) {
        free(p->rows[i].text);
        free(p->rows[i].href);
    }
    p->count = 0;
}
