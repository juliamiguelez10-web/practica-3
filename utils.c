#include "utils.h"


void replaceExtensionByIdx(const char * fileName, char * indexName){
    size_t i = 0;
    int lastDot = -1;

    if(fileName == NULL || indexName == NULL){
        return;
    }

    while(fileName[i] != '\0'){
        indexName[i] = fileName[i];
        if(fileName[i] == '.'){
            lastDot = (int) i;
        }
        i++;
    }

    indexName[i] = '\0';

    if(lastDot > 0 && (i - (size_t)lastDot - 1) == 3){
        indexName[lastDot + 1] = 'i';
        indexName[lastDot + 2] = 'd';
        indexName[lastDot + 3] = 'x';
    }
}

bool createTable(const char * tableName){
    FILE *f = NULL;
    int u = NO_DELETED_REGISTERS; /*vale -1*/
    char *indexName = NULL;
    bool ok = false;

    if (tableName == NULL) {
        return false;
    }

    /* Miramos si el .dat ya existe */
    f = fopen(tableName, "rb");
    if(f != NULL){
        fclose(f);
    }
    else{
        /* Si no existe, lo creamos nuevo en binario */
        f= fopen(tableName, "wb+");
        if(f == NULL){
            return false;
        }
        if(fwrite(&u, sizeof(int), 1, f) != 1){
            fclose(f);
            return false;
        }
        fclose(f);
        
    }

    indexName = (char *) malloc(strlen(tableName) +1);
    if(indexName == NULL){
        return false;
    }

    replaceExtensionByIdx(tableName, indexName);
    ok = createIndex(indexName);
    free(indexName);
    return ok;
    
}

bool createIndex(const char * indexName){
    FILE *f = NULL;
    int u = NO_DELETED_REGISTERS;

    if(indexName == NULL){
        return false;
    }

    /* Comprobamos si ya existe intentando abrirlo para lectura binaria */
    f = fopen(indexName, "rb");
    if(f != NULL){
        fclose(f);
        return true;
    }

    /* Si no existe, lo creamos nuevo en binario */
    f = fopen(indexName, "wb+");
    if(f == NULL){
        return false;
    }

    /* Escribimos la cabecera: root = -1 y deleted = -1 */
    if(fwrite(&u, sizeof(int), 1, f)!= 1){
        fclose(f);
        return false;
    }

    if(fwrite(&u, sizeof(int), 1, f) !=1){
        fclose(f);
        return false;
    }

    fclose(f);
    return true;
}

bool findKey(const char * book_id, const char * indexName, int * nodeIDOrDataOffset){
    FILE *f = NULL;
    Node n;
    int currentID = NO_DELETED_REGISTERS;
    int lastID = NO_DELETED_REGISTERS;

    int cmp;

    if(book_id == NULL || indexName == NULL || nodeIDOrDataOffset == NULL){
        return false;
    }

    f= fopen(indexName, "rb");
    if(f == NULL){
        return false;
    }

    if(fread(&currentID, sizeof(int), 1, f) !=1 || currentID == NO_DELETED_REGISTERS){
        *nodeIDOrDataOffset = NO_DELETED_REGISTERS;
        fclose(f);
        return false;
    }

    while(currentID != NO_DELETED_REGISTERS){
        lastID = currentID;
        if(fseek(f, (long)INDEX_HEADER_SIZE + (long)currentID * (long)sizeof(Node), SEEK_SET) !=0 ||fread(&n, sizeof(Node), 1, f) !=1){
            fclose(f);
            return false;
        }

        cmp= strncmp(book_id, n.book_id, PK_SIZE);
        if(cmp == 0){
            *nodeIDOrDataOffset = n.offset;
            fclose(f);
            return true;
        }else if(cmp < 0){
            currentID = n.left;
        }else{
            currentID = n.right;
        }
    }
    *nodeIDOrDataOffset = lastID;

    fclose(f);
    return false;
}

bool addTableEntry(Book * book, const char * tableName, const char * indexName){
    FILE *f = NULL;

    int dummy = NO_DELETED_REGISTERS;
    int prevOffset = 0; 
    int currOffset = NO_DELETED_REGISTERS;
    int nextOffset = NO_DELETED_REGISTERS;
    int holeTitleLen = 0;
    int holeTotalSize = 0;
    int titleLen = 0;
    int neededSize = 0;
    int bookOffset = NO_DELETED_REGISTERS;
    bool foundHole = false;

    if(book == NULL || book->title == NULL || tableName == NULL || indexName == NULL){
        return false;
    }

    if(findKey(book->book_id, indexName, &dummy)){
        fprintf(stderr, "Error: clave duplicada.\n");
        return false;
    }

    titleLen = (int)book->title_len;
    neededSize = PK_SIZE + (int)sizeof(int) + titleLen;

    f = fopen(tableName, "rb+");
    if(f == NULL){
        return false;
    }

    if(fread(&currOffset, sizeof(int), 1, f) != 1){
        fclose(f);
        return false;
    }

    /*Busqueda First-fit */
    while(currOffset != NO_DELETED_REGISTERS){
        fseek(f, (long)currOffset, SEEK_SET);
        if(fread(&nextOffset, sizeof(int), 1, f) != 1 ||
           fread(&holeTitleLen, sizeof(int), 1, f) != 1){
            fclose(f);
            return false;
        }

        holeTotalSize = PK_SIZE + (int)sizeof(int) + holeTitleLen;
        if(holeTotalSize >= neededSize){
            int remaining = holeTotalSize - neededSize;
            int minHoleHeader = PK_SIZE + (int)sizeof(int);
            bookOffset = currOffset;
            foundHole = true;

            if(remaining >= minHoleHeader){
                /* Dividimos el hueco y creamos uno nuevo con el espacio sobrante */
                int newHoleOffset = currOffset + neededSize;
                int newHoleTitleLen = remaining - minHoleHeader;

                fseek(f, (long)newHoleOffset, SEEK_SET);
                fwrite(&nextOffset, sizeof(int), 1, f);
                fwrite(&newHoleTitleLen, sizeof(int), 1, f);

                fseek(f, (long)prevOffset, SEEK_SET);
                fwrite(&newHoleOffset, sizeof(int), 1, f);
            } else {
                /* El hueco queda asignado y saltamos al siguiente de la lista */
                fseek(f, (long)prevOffset, SEEK_SET);
                fwrite(&nextOffset, sizeof(int), 1, f);
            }
            break;
        }

        prevOffset = currOffset;
        currOffset = nextOffset;
    }

    if(!foundHole){
        fseek(f, 0, SEEK_END);
        bookOffset = (int)ftell(f);
    }

    /* Escribimos los 3 campos del registro por separado */
    fseek(f, (long)bookOffset, SEEK_SET);
    fwrite(book->book_id, PK_SIZE, 1, f);
    fwrite(&titleLen, sizeof(int), 1, f);
    fwrite(book->title, (size_t)titleLen, 1, f);

    fclose(f);

    return addIndexEntry(book->book_id, bookOffset, indexName);
}

bool addIndexEntry(char * book_id, int bookOffset, const char * indexName){
    FILE *f = NULL;

    int parent_ID = NO_DELETED_REGISTERS;
    int root = NO_DELETED_REGISTERS;
    int deleted = NO_DELETED_REGISTERS;
    int newNodeID = NO_DELETED_REGISTERS;
    Node newNode, auxNode;

    if(book_id == NULL || indexName == NULL){
        return false;
    }

    if(findKey(book_id, indexName, &parent_ID)){
        return false;
    }

    /*lectura y escritura */
    f= fopen(indexName, "rb+");
    if(f == NULL){
        return false;
    }

    if(fread(&root, sizeof(int), 1, f) !=1 || fread(&deleted, sizeof(int), 1, f) !=1){
        fclose(f);
        return false;
    }

    if(deleted != NO_DELETED_REGISTERS){
        newNodeID = deleted;
        fseek(f, (long)INDEX_HEADER_SIZE + (long)newNodeID * (long)sizeof(Node), SEEK_SET);
        
        if(fread(&auxNode, sizeof(Node), 1, f) !=1){
            fclose(f);
            return false;
        }

        deleted = auxNode.left;
        fseek(f, sizeof(int), SEEK_SET);
        fwrite(&deleted, sizeof(int), 1, f);

    }else{
        fseek(f, 0, SEEK_END);
        newNodeID = (int)((ftell(f) - INDEX_HEADER_SIZE) / (long)sizeof(Node));

    }

    memcpy(newNode.book_id, book_id, PK_SIZE);
    newNode.left = NO_DELETED_REGISTERS;
    newNode.right = NO_DELETED_REGISTERS;
    newNode.parent = parent_ID;
    newNode.offset = bookOffset;

    fseek(f, (long)INDEX_HEADER_SIZE + (long)newNodeID * (long)sizeof(Node), SEEK_SET);
    fwrite(&newNode, sizeof(Node), 1, f);

    if(root == NO_DELETED_REGISTERS){
        root = newNodeID;
        fseek(f, 0, SEEK_SET);
        fwrite(&root, sizeof(int), 1, f);
    }else{
        long parentPos = (long)INDEX_HEADER_SIZE + (long)parent_ID * (long)sizeof(Node);
        fseek(f, parentPos, SEEK_SET);
        fread(&auxNode, sizeof(Node), 1, f);

        if(strncmp(book_id, auxNode.book_id, PK_SIZE) < 0){
            auxNode.left = newNodeID;
        } else {
            auxNode.right = newNodeID;
        }

        fseek(f, parentPos, SEEK_SET);
        fwrite(&auxNode, sizeof(Node), 1, f);
    }

    fclose(f);
    return true;

}

void printTree(size_t level, const char * indexName){
    FILE *f = NULL;
    int root = NO_DELETED_REGISTERS;

    if(indexName == NULL){
        return;
    }

    f = fopen(indexName, "rb");
    if ( f == NULL){
        return;
    }

    if(fread(&root, sizeof(int), 1, f) == 1 && root != NO_DELETED_REGISTERS){
        printTreeRec(f, root, 0, level, ' ');
    }

    fclose(f);
}

void printTreeRec(FILE *f, int nodeId, size_t depth, size_t maxLevel, char branch){
    Node n;
    size_t i = 0;
    long pos = 0;

    if(nodeId < 0 || depth > maxLevel){
        return;
    }

    pos = (long) INDEX_HEADER_SIZE + (long)nodeId * (long)sizeof(Node);
    if(fseek(f, pos, SEEK_SET) != 0){
        return;
    }

    if(fread(&n, sizeof(Node), 1, f) != 1){
        return;
    }

    for(i=0; i<depth; i++){
        printf("   ");
    }

    if(depth > 0){
        printf(" %c ", branch);
    }

    printf("%.4s (%d): %d\n", n.book_id, nodeId, n.offset);

    if (depth < maxLevel) {
        printTreeRec(f, n.left, depth + 1, maxLevel, 'l');
        printTreeRec(f, n.right, depth + 1, maxLevel, 'r');
    }
}



