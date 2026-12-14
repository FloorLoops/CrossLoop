"""Bounded text extraction for local feed import and approved preview helpers."""

import re
from html.parser import HTMLParser
from urllib.parse import urljoin, urlsplit
from urllib.request import HTTPRedirectHandler

MAX_RESPONSE = 256 * 1024
MAX_TEXT = 20_000
MAX_LINKS = 16
PAGE_ID = re.compile(r"[a-f0-9]{16}")


def https_url(url):
    if len(url) > 2048 or any(ord(char) <= 32 or ord(char) == 127 for char in url):
        raise ValueError("Invalid page URL")
    parts = urlsplit(url)
    if parts.scheme != "https" or not parts.hostname or parts.username or parts.password is not None:
        raise ValueError("Use a public HTTPS URL without embedded credentials")
    return parts._replace(fragment="").geturl()


class HttpsRedirect(HTTPRedirectHandler):
    max_redirections = 3
    max_repeats = 1

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return super().redirect_request(req, fp, code, msg, headers, https_url(newurl))


class ArticleParser(HTMLParser):
    hidden = {"script", "style", "svg", "iframe", "noscript", "template"}
    blocks = {"p", "li", "div", "br", "h1", "h2", "h3", "article", "section", "blockquote"}

    def __init__(self, url):
        super().__init__(convert_charrefs=True)
        self.url = url
        self.skip = None
        self.in_head = False
        self.in_title = False
        self.title = []
        self.body = []
        self.links = []

    def handle_starttag(self, tag, attrs):
        if self.skip:
            return
        if tag in self.hidden:
            self.skip = tag
        elif tag == "head":
            self.in_head = True
        elif tag == "title":
            self.in_title = True
        elif not self.in_head and tag in self.blocks:
            self.body.append("\n")
        elif not self.in_head and tag == "a" and len(self.links) < MAX_LINKS:
            href = dict(attrs).get("href")
            if not href or href.startswith("#"):
                return
            try:
                link = https_url(urljoin(self.url, href))
            except ValueError:
                return
            if link not in self.links:
                self.links.append(link)

    def handle_endtag(self, tag):
        if self.skip:
            if tag == self.skip:
                self.skip = None
            return
        if tag == "head":
            self.in_head = False
        elif tag == "title":
            self.in_title = False
        elif tag in self.blocks:
            self.body.append("\n")

    def handle_data(self, data):
        if not self.skip:
            if self.in_title:
                self.title.append(data)
            elif not self.in_head:
                self.body.append(data)


def extract(source, url, *, html=True):
    url = https_url(url)
    if len(source) > MAX_RESPONSE:
        raise ValueError("Page exceeds the document limit")
    parser = ArticleParser(url)
    if html:
        parser.feed(source)
        parser.close()
    text = "".join(parser.body) if html else source
    lines = [" ".join(line.split()) for line in text.splitlines()]
    article = "\n\n".join(line for line in lines if line)
    if not article:
        raise ValueError("The page contains no readable text")
    title = " ".join("".join(parser.title).split())[:100] or urlsplit(url).hostname
    article = article.encode()[:MAX_TEXT].decode("utf-8", errors="ignore")
    return {"title": title, "text": article, "links": parser.links}


def document(page):
    lines = []
    for i, url in enumerate(page["links"], 1):
        encoded = url.encode()
        short = encoded[:96].decode("utf-8", errors="ignore")
        lines.append(f"{i}. {short}{'...' if len(encoded) > 96 else ''}")
    links = "\n".join(lines)
    return f'{page["title"]}\n\n{page["text"]}' + (f"\n\nLinks\n{links}\n" if links else "\n")
