.pragma library

var ORDER = ["read", "reading", "planned", "abandoned"];

// Finished books in the order they were finished, then the rest by how close
// they are to it. A book does not know its volume number.
function ordered(books) {
    return books.slice().sort(function (a, b) {
        return ORDER.indexOf(a.status) - ORDER.indexOf(b.status)
            || (a.endDate || "").localeCompare(b.endDate || "")
            || a.title.localeCompare(b.title);
    });
}

// Mean of the rated books, 0 when there are none.
function averageRating(books) {
    var rated = books.filter(function (book) { return book.rating > 0; });
    return rated.length === 0 ? 0
        : rated.reduce(function (sum, book) { return sum + book.rating; }, 0) / rated.length;
}

// Books to choose from: those already in the series, then others by the same
// authors, then the rest by title. The query matches title, author or series.
function pickable(books, seriesName, query) {
    var wanted = query.trim().toLowerCase();
    var authors = {};
    books.forEach(function (book) {
        if (seriesName !== "" && book.series === seriesName)
            authors[book.author] = true;
    });
    function rank(book) {
        return seriesName !== "" && book.series === seriesName ? 0 : authors[book.author] ? 1 : 2;
    }
    return books.filter(function (book) {
        return (book.title + "\n" + book.author + "\n" + book.series).toLowerCase().indexOf(wanted) >= 0;
    }).sort(function (a, b) {
        return rank(a) - rank(b) || a.title.localeCompare(b.title);
    });
}
